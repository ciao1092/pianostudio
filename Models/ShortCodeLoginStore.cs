using System.Collections.Concurrent;
using System.Security.Claims;
using System.Security.Cryptography;
using System.Text;
using Microsoft.AspNetCore.Authentication.Cookies;

namespace pianostudio.Models;

/// <summary>
/// One-time codes issued after a Nextcloud browser login and redeemed by the
/// desktop client to obtain its own session cookie. Codes are short-lived,
/// single-use, stored hashed, and failed exchanges are rate-limited per client.
/// </summary>
public sealed class ShortCodeLoginStore
{
    private const string Alphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    private const int CodeLength = 8;
    private const int MaxFailuresPerWindow = 10;

    private static readonly TimeSpan CodeLifetime = TimeSpan.FromMinutes(5);
    private static readonly TimeSpan FailureWindow = TimeSpan.FromMinutes(5);

    private readonly ConcurrentDictionary<string, CodeEntry> _codes = new();
    private readonly ConcurrentDictionary<string, FailureEntry> _failures = new();

    private sealed class CodeEntry
    {
        public required DateTimeOffset ExpiresAt { get; init; }
        public required IReadOnlyList<StoredClaim> Claims { get; init; }
    }

    private sealed record StoredClaim(
        string Type,
        string Value,
        string ValueType,
        string Issuer,
        string OriginalIssuer);

    private sealed class FailureEntry
    {
        public DateTimeOffset WindowStartedAt { get; set; }
        public int Count { get; set; }
    }

    public string CreateCode(ClaimsPrincipal user)
    {
        RemoveExpiredCodes();

        Span<byte> bytes = stackalloc byte[CodeLength];
        RandomNumberGenerator.Fill(bytes);

        var chars = new char[CodeLength];
        for (var i = 0; i < CodeLength; i++)
        {
            chars[i] = Alphabet[bytes[i] & 31];
        }

        var code = new string(chars);
        var claims = user.Claims
            .Select(claim => new StoredClaim(
                claim.Type,
                claim.Value,
                claim.ValueType,
                claim.Issuer,
                claim.OriginalIssuer))
            .ToArray();

        _codes[HashCode(code)] = new CodeEntry
        {
            ExpiresAt = DateTimeOffset.UtcNow.Add(CodeLifetime),
            Claims = claims,
        };

        return $"{code[..4]}-{code[4..]}";
    }

    public bool TryRedeem(string? input, out ClaimsPrincipal? principal)
    {
        principal = null;

        var code = NormalizeCode(input);
        if (code is null)
        {
            return false;
        }

        if (!_codes.TryRemove(HashCode(code), out var entry))
        {
            return false;
        }

        if (entry.ExpiresAt <= DateTimeOffset.UtcNow)
        {
            return false;
        }

        var claims = entry.Claims.Select(claim => new Claim(
            claim.Type,
            claim.Value,
            claim.ValueType,
            claim.Issuer,
            claim.OriginalIssuer));
        var identity = new ClaimsIdentity(claims, CookieAuthenticationDefaults.AuthenticationScheme);

        principal = new ClaimsPrincipal(identity);
        return true;
    }

    public bool IsRateLimited(string clientKey)
    {
        if (!_failures.TryGetValue(clientKey, out var failure))
        {
            return false;
        }

        lock (failure)
        {
            if (DateTimeOffset.UtcNow - failure.WindowStartedAt > FailureWindow)
            {
                _failures.TryRemove(clientKey, out _);
                return false;
            }

            return failure.Count >= MaxFailuresPerWindow;
        }
    }

    public void RecordFailure(string clientKey)
    {
        var now = DateTimeOffset.UtcNow;
        var failure = _failures.GetOrAdd(clientKey, _ => new FailureEntry
        {
            WindowStartedAt = now,
        });

        lock (failure)
        {
            if (now - failure.WindowStartedAt > FailureWindow)
            {
                failure.WindowStartedAt = now;
                failure.Count = 0;
            }

            failure.Count++;
        }

        if (_failures.Count > 1000)
        {
            RemoveExpiredFailures(now);
        }
    }

    public void ResetFailures(string clientKey)
    {
        _failures.TryRemove(clientKey, out _);
    }

    private static string? NormalizeCode(string? input)
    {
        if (string.IsNullOrWhiteSpace(input))
        {
            return null;
        }

        var normalized = new StringBuilder(CodeLength);
        foreach (var ch in input)
        {
            if (char.IsWhiteSpace(ch) || ch == '-')
            {
                continue;
            }

            var upper = char.ToUpperInvariant(ch);
            upper = upper switch
            {
                'I' or 'L' => '1',
                'O' => '0',
                _ => upper,
            };

            if (Alphabet.IndexOf(upper) < 0 || normalized.Length >= CodeLength)
            {
                return null;
            }

            normalized.Append(upper);
        }

        return normalized.Length == CodeLength ? normalized.ToString() : null;
    }

    private static string HashCode(string normalizedCode)
    {
        var hash = SHA256.HashData(Encoding.ASCII.GetBytes(normalizedCode));
        return Convert.ToHexString(hash);
    }

    private void RemoveExpiredCodes()
    {
        var now = DateTimeOffset.UtcNow;
        foreach (var pair in _codes)
        {
            if (pair.Value.ExpiresAt <= now)
            {
                _codes.TryRemove(pair.Key, out _);
            }
        }
    }

    private void RemoveExpiredFailures(DateTimeOffset now)
    {
        foreach (var pair in _failures)
        {
            lock (pair.Value)
            {
                if (now - pair.Value.WindowStartedAt > FailureWindow)
                {
                    _failures.TryRemove(pair.Key, out _);
                }
            }
        }
    }
}
