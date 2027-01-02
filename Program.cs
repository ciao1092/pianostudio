using System.Globalization;
using System.Net;
using System.Security.Claims;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.Authentication.Cookies;
using Microsoft.AspNetCore.Authentication.OpenIdConnect;
using Microsoft.AspNetCore.HttpOverrides;
using Microsoft.AspNetCore.StaticFiles;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.FileProviders;
using Microsoft.IdentityModel.Protocols.OpenIdConnect;
using pianostudio.Data;
using pianostudio.Models;

namespace pianostudio;

internal class Program
{


    static bool IsLocal(ClaimsPrincipal user) => user.HasClaim("Local", $"{true}");

    static string InjectBasePath(string html, PathString pathBase)
    {
        var baseHref = WebUtility.HtmlEncode($"{pathBase}/");
        return html.Replace(
            "<head>",
            $"<head>\n    <base href=\"{baseHref}\" />",
            StringComparison.OrdinalIgnoreCase);
    }

    static string? GetOwnerId(ClaimsPrincipal user)
    {
        if (user.Identity?.IsAuthenticated != true)
        {
            return null;
        }

        if (IsLocal(user))
        {
            var username = user.FindFirstValue(ClaimTypes.Name);
            return string.IsNullOrWhiteSpace(username) ? null : $"local:{username}";
        }

        var subject = user.FindFirstValue(ClaimTypes.NameIdentifier)
            ?? user.FindFirstValue("sub");

        if (string.IsNullOrWhiteSpace(subject))
        {
            return null;
        }

        var issuer = user.FindFirstValue("iss");
        return string.IsNullOrWhiteSpace(issuer)
            ? $"oidc:{subject}"
            : $"oidc:{issuer}:{subject}";
    }

    static double ToMinutes(double seconds) => Math.Round(seconds / 60.0, 1);

    static string GetDisplayName(ClaimsPrincipal user)
    {
        var fullName = $"{user.FindFirstValue(ClaimTypes.GivenName)} {user.FindFirstValue(ClaimTypes.Surname)}".Trim();
        if (!string.IsNullOrWhiteSpace(fullName))
        {
            return fullName;
        }

        var userName = user.Identity?.Name?.Trim();
        return string.IsNullOrWhiteSpace(userName) ? "Utente" : userName;
    }

    static string FallbackDisplayName(string ownerId)
    {
        var value = ownerId;
        if (value.StartsWith("local:", StringComparison.OrdinalIgnoreCase))
        {
            value = value["local:".Length..];
        }
        else if (value.StartsWith("oidc:", StringComparison.OrdinalIgnoreCase))
        {
            var parts = value.Split(':', StringSplitOptions.RemoveEmptyEntries);
            value = parts.Length > 0 ? parts[^1] : value;
        }

        value = value.Replace('_', ' ').Replace('.', ' ').Trim();
        if (value.Length > 24)
        {
            value = value[..8] + "…";
        }

        if (value.Length == 0)
        {
            return "Utente";
        }

        return char.ToUpper(value[0], CultureInfo.InvariantCulture) + value[1..];
    }

    static string MonthKey(DateTime monthStart) =>
        monthStart.ToString("yyyy-MM", CultureInfo.InvariantCulture);

    static DateTime? TryParseMonthKey(string? monthKey)
    {
        if (string.IsNullOrWhiteSpace(monthKey))
        {
            return null;
        }

        return DateTime.TryParseExact(
            $"{monthKey.Trim()}-01",
            "yyyy-MM-dd",
            CultureInfo.InvariantCulture,
            DateTimeStyles.None,
            out var parsed)
            ? parsed
            : null;
    }

    static string CompareWinner(CompetitionStatsDto me, CompetitionStatsDto opponent)
    {
        if (me.Seconds > opponent.Seconds) return "me";
        if (opponent.Seconds > me.Seconds) return "opponent";
        return "tie";
    }

    static bool IsUsablePictureUrl(string? picture) =>
        !string.IsNullOrWhiteSpace(picture) &&
        Uri.TryCreate(picture, UriKind.Absolute, out var pictureUri) &&
        (pictureUri.Scheme == Uri.UriSchemeHttp || pictureUri.Scheme == Uri.UriSchemeHttps);

    static async Task<IResult> ProxyPictureAsync(
        string? picture,
        IHttpClientFactory httpClientFactory,
        HttpContext ctx)
    {
        if (!IsUsablePictureUrl(picture))
        {
            return Results.NotFound();
        }

        var pictureUri = new Uri(picture!);
        try
        {
            var client = httpClientFactory.CreateClient();
            using var response = await client.GetAsync(
                pictureUri, HttpCompletionOption.ResponseHeadersRead, ctx.RequestAborted);
            var mediaType = response.Content.Headers.ContentType?.MediaType;
            if (mediaType is null || !mediaType.StartsWith("image/", StringComparison.OrdinalIgnoreCase))
            {
                return Results.NotFound();
            }

            var isCustomAvatar = response.Headers.TryGetValues("X-NC-IsCustomAvatar", out var customValues)
                ? customValues.FirstOrDefault()
                : null;
            if (string.Equals(isCustomAvatar, "0", StringComparison.Ordinal))
            {
                return Results.NotFound();
            }

            await using var stream = await response.Content.ReadAsStreamAsync(ctx.RequestAborted);
            using var buffer = new MemoryStream();
            var chunk = new byte[8192];
            int read;
            while ((read = await stream.ReadAsync(chunk, ctx.RequestAborted)) > 0)
            {
                if (buffer.Length + read > 5 * 1024 * 1024)
                {
                    return Results.StatusCode(StatusCodes.Status502BadGateway);
                }
                buffer.Write(chunk, 0, read);
            }

            if (buffer.Length == 0)
            {
                return Results.NotFound();
            }

            return Results.File(buffer.ToArray(), mediaType);
        }
        catch (HttpRequestException)
        {
            return Results.NotFound();
        }
        catch (TaskCanceledException) when (!ctx.RequestAborted.IsCancellationRequested)
        {
            return Results.NotFound();
        }
    }

    static string? GetFallbackPictureUrl(IConfiguration configuration, string ownerId)
    {
        if (!ownerId.StartsWith("oidc:", StringComparison.Ordinal))
        {
            return null;
        }

        var subject = ownerId[(ownerId.LastIndexOf(':') + 1)..].Trim();
        var authority = configuration["OIDC:Authority"];
        if (string.IsNullOrWhiteSpace(subject) ||
            string.IsNullOrWhiteSpace(authority) ||
            !Uri.TryCreate(authority.TrimEnd('/') + "/", UriKind.Absolute, out var authorityUri))
        {
            return null;
        }

        // Nextcloud exposes custom profile pictures at /avatar/{user}/{size}.
        return new Uri(authorityUri, $"avatar/{Uri.EscapeDataString(subject)}/64").ToString();
    }

    static string? ResolvePictureUrl(AppUser profile, IConfiguration configuration) =>
        IsUsablePictureUrl(profile.PictureUrl)
            ? profile.PictureUrl
            : GetFallbackPictureUrl(configuration, profile.OwnerId);

    static bool HasPicture(AppUser profile, IConfiguration configuration) =>
        IsUsablePictureUrl(ResolvePictureUrl(profile, configuration));

    static async Task<AppUser> EnsureUserProfileAsync(ClaimsPrincipal user, string ownerId, AppDbContext db)
    {
        var displayName = GetDisplayName(user);
        var picture = user.FindFirstValue("picture");
        if (string.IsNullOrWhiteSpace(picture))
        {
            picture = null;
        }

        var profile = await db.AppUsers.FirstOrDefaultAsync(appUser => appUser.OwnerId == ownerId);
        var now = DateTime.UtcNow;
        if (profile is null)
        {
            profile = new AppUser
            {
                OwnerId = ownerId,
                DisplayName = displayName,
                PictureUrl = picture,
                LastSeenAt = now,
            };
            db.AppUsers.Add(profile);
            try
            {
                await db.SaveChangesAsync();
                return profile;
            }
            catch (DbUpdateException)
            {
                db.Entry(profile).State = EntityState.Detached;
                return await db.AppUsers.FirstAsync(appUser => appUser.OwnerId == ownerId);
            }
        }

        var changed = false;
        if (profile.DisplayName != displayName)
        {
            profile.DisplayName = displayName;
            changed = true;
        }

        if (profile.PictureUrl != picture)
        {
            profile.PictureUrl = picture;
            changed = true;
        }

        if (changed || now - profile.LastSeenAt > TimeSpan.FromMinutes(5))
        {
            profile.LastSeenAt = now;
            await db.SaveChangesAsync();
        }

        return profile;
    }

    static async Task<AppUser> GetOrCreateProfileAsync(AppDbContext db, string ownerId)
    {
        var profile = await db.AppUsers.FirstOrDefaultAsync(appUser => appUser.OwnerId == ownerId);
        if (profile is not null)
        {
            return profile;
        }

        profile = new AppUser
        {
            OwnerId = ownerId,
            DisplayName = FallbackDisplayName(ownerId),
            LastSeenAt = DateTime.UtcNow,
        };
        db.AppUsers.Add(profile);
        try
        {
            await db.SaveChangesAsync();
            return profile;
        }
        catch (DbUpdateException)
        {
            db.Entry(profile).State = EntityState.Detached;
            return await db.AppUsers.FirstAsync(appUser => appUser.OwnerId == ownerId);
        }
    }

    static async Task<List<AppUser>> GetKnownUsersAsync(AppDbContext db, string currentOwnerId)
    {
        var users = await db.AppUsers
            .Where(appUser => appUser.OwnerId != currentOwnerId)
            .ToListAsync();

        var knownIds = users.Select(appUser => appUser.OwnerId).ToHashSet(StringComparer.Ordinal);
        var slotOwnerIds = await db.Slots
            .AsNoTracking()
            .Where(slot => slot.OwnerId != currentOwnerId)
            .Select(slot => slot.OwnerId)
            .Distinct()
            .ToListAsync();

        var addedUsers = new List<AppUser>();
        foreach (var ownerId in slotOwnerIds)
        {
            if (!knownIds.Add(ownerId))
            {
                continue;
            }

            var placeholder = new AppUser
            {
                OwnerId = ownerId,
                DisplayName = FallbackDisplayName(ownerId),
                LastSeenAt = DateTime.UtcNow,
            };
            db.AppUsers.Add(placeholder);
            users.Add(placeholder);
            addedUsers.Add(placeholder);
        }

        if (addedUsers.Count > 0)
        {
            try
            {
                await db.SaveChangesAsync();
            }
            catch (DbUpdateException)
            {
                foreach (var addedUser in addedUsers)
                {
                    db.Entry(addedUser).State = EntityState.Detached;
                }

                users = await db.AppUsers
                    .Where(appUser => appUser.OwnerId != currentOwnerId)
                    .ToListAsync();
            }
        }

        return users
            .OrderBy(appUser => appUser.DisplayName, StringComparer.CurrentCultureIgnoreCase)
            .ToList();
    }

    static async Task<CompetitionStatsDto> ComputeMonthStatsAsync(
        AppDbContext db,
        string ownerId,
        DateTime monthStart,
        DateTime monthEnd)
    {
        var slots = await db.Slots
            .AsNoTracking()
            .Where(slot => slot.OwnerId == ownerId &&
                !slot.ExcludedFromStats &&
                slot.StartDateTime < monthEnd &&
                slot.EndDateTime > monthStart)
            .ToListAsync();

        var subjectSeconds = new Dictionary<string, double>(StringComparer.OrdinalIgnoreCase);
        var activeDays = new HashSet<DateOnly>();
        double totalSeconds = 0;
        double longestSessionSeconds = 0;
        var sessions = 0;

        foreach (var slot in slots)
        {
            var start = slot.StartDateTime;
            var end = slot.EndDateTime;
            if (start < monthStart) start = monthStart;
            if (end > monthEnd) end = monthEnd;

            var duration = (end - start).TotalSeconds;
            if (duration <= 0)
            {
                continue;
            }

            if ((slot.Materia ?? string.Empty).Contains("pausa", StringComparison.OrdinalIgnoreCase))
            {
                continue;
            }

            sessions++;
            totalSeconds += duration;
            longestSessionSeconds = Math.Max(longestSessionSeconds, duration);

            var materia = (slot.Materia ?? string.Empty).Trim();
            var subjectKey = materia.Length == 0 ? "Senza materia" : materia;
            subjectSeconds[subjectKey] = subjectSeconds.GetValueOrDefault(subjectKey) + duration;

            var cursor = start;
            while (cursor < end)
            {
                var nextDay = cursor.Date.AddDays(1);
                var next = end < nextDay ? end : nextDay;
                activeDays.Add(DateOnly.FromDateTime(cursor));
                cursor = next;
            }
        }

        return new CompetitionStatsDto
        {
            Minutes = ToMinutes(totalSeconds),
            Seconds = totalSeconds,
            Sessions = sessions,
            ActiveDays = activeDays.Count,
            LongestSessionMinutes = ToMinutes(longestSessionSeconds),
            AverageSessionMinutes = sessions > 0 ? ToMinutes(totalSeconds / sessions) : 0,
            Subjects = subjectSeconds
                .OrderByDescending(entry => entry.Value)
                .Select(entry => new CompetitionSubjectDto
                {
                    Materia = entry.Key,
                    Minutes = ToMinutes(entry.Value),
                })
                .ToList(),
        };
    }

    static ChallengeMonth BuildMonthSnapshot(
        int challengeId,
        string month,
        string userAId,
        string userBId,
        CompetitionStatsDto userAStats,
        CompetitionStatsDto userBStats)
    {
        string? winnerOwnerId = null;
        if (userAStats.Seconds > userBStats.Seconds)
        {
            winnerOwnerId = userAId;
        }
        else if (userBStats.Seconds > userAStats.Seconds)
        {
            winnerOwnerId = userBId;
        }

        return new ChallengeMonth
        {
            ChallengeId = challengeId,
            Month = month,
            UserAMinutes = userAStats.Minutes,
            UserBMinutes = userBStats.Minutes,
            UserASessions = userAStats.Sessions,
            UserBSessions = userBStats.Sessions,
            UserAActiveDays = userAStats.ActiveDays,
            UserBActiveDays = userBStats.ActiveDays,
            UserALongestSessionMinutes = userAStats.LongestSessionMinutes,
            UserBLongestSessionMinutes = userBStats.LongestSessionMinutes,
            UserAAverageSessionMinutes = userAStats.AverageSessionMinutes,
            UserBAverageSessionMinutes = userBStats.AverageSessionMinutes,
            WinnerOwnerId = winnerOwnerId,
            FinalizedAt = DateTime.UtcNow,
        };
    }

    static CompetitionStatsDto StatsFromSnapshot(
        double minutes,
        int sessions,
        int activeDays,
        double longestSessionMinutes,
        double averageSessionMinutes) =>
        new()
        {
            Minutes = minutes,
            Seconds = minutes * 60,
            Sessions = sessions,
            ActiveDays = activeDays,
            LongestSessionMinutes = longestSessionMinutes,
            AverageSessionMinutes = averageSessionMinutes,
        };

    public static void Main(string[] args)
    {
        var contentTypeProvider = new FileExtensionContentTypeProvider();

        var builder = WebApplication.CreateBuilder(args);

        var connectionString = builder.Configuration.GetConnectionString("DefaultConnection");


        // builder.Services
        //     .AddAuthentication(options => {
        //         options.DefaultScheme = CookieAuthenticationDefaults.AuthenticationScheme;
        //     })
        //     .AddCookie(options =>
        //     {
        //         options.LoginPath = "/pianostudio/login";
        //         options.Cookie.Name = "pianostudio-auth";
        //         options.Cookie.HttpOnly = true;
        //         options.Cookie.SecurePolicy = CookieSecurePolicy.Always;
        //         options.Cookie.SameSite = SameSiteMode.Strict;


        //         // options.Events.OnRedirectToLogin = context =>
        //         // {
        //         //     context.Response.StatusCode = StatusCodes.Status401Unauthorized;
        //         //     return Task.CompletedTask;
        //         // };

        //         // options.Events.OnRedirectToAccessDenied = context =>
        //         // {
        //         //     context.Response.StatusCode = StatusCodes.Status403Forbidden;
        //         //     return Task.CompletedTask;
        //         // };

        //     });

        builder.Services
            .AddAuthentication(options =>
            {
                options.DefaultScheme = CookieAuthenticationDefaults.AuthenticationScheme;
                options.DefaultChallengeScheme = CookieAuthenticationDefaults.AuthenticationScheme;
            })
            .AddCookie(options =>
            {
                options.LoginPath = "/login";
                options.Cookie.Name = "pianostudio-auth";
                options.Cookie.Path = "/";
                options.Cookie.HttpOnly = true;
                options.Cookie.SecurePolicy = CookieSecurePolicy.Always;
                options.Cookie.SameSite = SameSiteMode.Strict;
            })
            .AddOpenIdConnect(options =>
            {
                options.Authority = builder.Configuration["OIDC:Authority"];
                options.ClientId = builder.Configuration["OIDC:ClientId"];
                options.ClientSecret = builder.Configuration["OIDC:ClientSecret"];
                options.ResponseType = "code";
                options.UsePkce = true;
                options.SaveTokens = true;

                options.GetClaimsFromUserInfoEndpoint = true;
                options.ClaimActions.MapUniqueJsonKey(ClaimTypes.Name, "name");
                options.ClaimActions.MapUniqueJsonKey(ClaimTypes.GivenName, "given_name");
                options.ClaimActions.MapUniqueJsonKey(ClaimTypes.Surname, "family_name");
                options.ClaimActions.MapUniqueJsonKey(ClaimTypes.Email, "email");
                options.ClaimActions.MapUniqueJsonKey("picture", "picture");

            });


        builder.Services.AddAuthorization();
        builder.Services.AddSingleton<ShortCodeLoginStore>();
        builder.Services.AddHttpClient();

        // // Add services to the container.
        // // Learn more about configuring OpenAPI at https://aka.ms/aspnet/openapi
        // builder.Services.AddOpenApi();

        builder.Services.AddDbContext<AppDbContext>(options =>
        {
            options.UseMySQL(connectionString!);
        });

        var app = builder.Build();

        var fwd_hdr = new ForwardedHeadersOptions
        {
            ForwardedHeaders = ForwardedHeaders.XForwardedFor | ForwardedHeaders.XForwardedProto | ForwardedHeaders.XForwardedHost,
        };

        fwd_hdr.KnownIPNetworks.Clear();
        fwd_hdr.KnownProxies.Clear();
        app.UseForwardedHeaders(fwd_hdr);

        app.UsePathBase("/pianostudio");
        app.UseRouting();

        app.UseAuthentication();
        app.UseAuthorization();

        app.Use(async (context, next) =>
        {
            context.Response.Headers.CacheControl = "no-store, no-cache, must-revalidate, max-age=0";
            context.Response.Headers.Pragma = "no-cache";
            context.Response.Headers.Expires = "0";

            await next();
        });

#if DEBUG
        app.MapGet("/debug", (HttpRequest req) => new
        {
            Scheme = req.Scheme,
            Host = req.Host.ToString(),
            PathBase = req.PathBase.ToString(),
            Headers = new
            {
                XForwardedProto = req.Headers["X-Forwarded-Proto"].ToString(),
                XForwardedHost = req.Headers["X-Forwarded-Host"].ToString(),
                XTestProxy = req.Headers["X-Test-Proxy"].ToString()
            }
        }).AllowAnonymous();
#endif

        app.MapGet("/user/oid", (ClaimsPrincipal user) =>
        {
            return Results.Ok(new
            {
                user.Identity?.Name,
                Claims = user.Claims.Select(c => new
                {
                    c.Type,
                    c.Value
                })
            });
        }).RequireAuthorization();

        app.MapGet("/user", async (ClaimsPrincipal user, AppDbContext db) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is not null)
            {
                await EnsureUserProfileAsync(user, ownerId, db);
            }

            return Results.Ok(new
            {
                UserName = user.Identity?.Name,
                // GivenName = user.FindFirstValue(ClaimTypes.GivenName),
                // Surname = user.FindFirstValue(ClaimTypes.Surname),
                FullName = $"{user.FindFirstValue(ClaimTypes.GivenName)} {user.FindFirstValue(ClaimTypes.Surname)}".Trim(),
                Picture = user.FindFirstValue("picture"),
                Local = IsLocal(user),
            });
        }).RequireAuthorization();

        app.MapGet("/user/picture", async (
            ClaimsPrincipal user,
            AppDbContext db,
            IHttpClientFactory httpClientFactory,
            IConfiguration configuration,
            HttpContext ctx,
            string? ownerId) =>
        {
            var currentOwnerId = GetOwnerId(user);
            string? picture;
            if (string.IsNullOrWhiteSpace(ownerId) ||
                string.Equals(ownerId, currentOwnerId, StringComparison.Ordinal))
            {
                picture = user.FindFirstValue("picture");
            }
            else
            {
                var profile = await db.AppUsers
                    .AsNoTracking()
                    .FirstOrDefaultAsync(appUser => appUser.OwnerId == ownerId);
                picture = profile is not null
                    ? ResolvePictureUrl(profile, configuration)
                    : GetFallbackPictureUrl(configuration, ownerId);
            }

            return await ProxyPictureAsync(picture, httpClientFactory, ctx);
        }).RequireAuthorization();


        // // Configure the HTTP request pipeline.
        // if (app.Environment.IsDevelopment())
        // {
        //     app.MapOpenApi();
        // }

        // This is taken care of by NGINX:
        // app.UseHttpsRedirection();

        app.MapPost("/login", async (LoginRequest request, IConfiguration config, HttpContext ctx) =>
            {
                var username = config["Auth:Username"];
                var password = config["Auth:Password"];

                var name = config["Auth:Name"];
                var surname = config["Auth:Surname"];

                if (request.Username != username || request.Password != password) return Results.Unauthorized();

                var claims = new[]
                {
                new Claim(ClaimTypes.Name, username!),
                new Claim(ClaimTypes.GivenName, name!),
                new Claim(ClaimTypes.Surname, surname!),
                new Claim("Local", true.ToString()),
                };

                var identity = new ClaimsIdentity(claims, CookieAuthenticationDefaults.AuthenticationScheme);
                await ctx.SignInAsync(CookieAuthenticationDefaults.AuthenticationScheme, new ClaimsPrincipal(identity));

                return Results.Ok();
            }).AllowAnonymous();

        app.MapGet("/login/nextcloud", (string? client, HttpContext ctx) =>
                {
                    var basePath = ctx.Request.PathBase.ToString();
                    var isDesktopClient =
                        string.Equals(client, "1", StringComparison.OrdinalIgnoreCase) ||
                        string.Equals(client, "desktop", StringComparison.OrdinalIgnoreCase);

                    return Results.Challenge(
                        new AuthenticationProperties
                        {
                            RedirectUri = isDesktopClient
                                ? $"{basePath}/login/code"
                                : $"{basePath}/"
                        }, [OpenIdConnectDefaults.AuthenticationScheme]
                    );
                }).AllowAnonymous();

        app.MapGet("/login/code", (ClaimsPrincipal user, HttpContext ctx, ShortCodeLoginStore loginCodes) =>
        {
            var code = loginCodes.CreateCode(user);
            var templatePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "login-code.html");
            var html = InjectBasePath(
                File.ReadAllText(templatePath)
                    .Replace("{{CODE}}", WebUtility.HtmlEncode(code)),
                ctx.Request.PathBase);

            return Results.Content(html, "text/html; charset=utf-8");
        }).RequireAuthorization();

        app.MapPost("/auth/exchange", async (ExchangeLoginRequest request,
            HttpContext ctx, ShortCodeLoginStore loginCodes) =>
        {
            var clientKey = ctx.Connection.RemoteIpAddress?.ToString() ?? "unknown";
            if (loginCodes.IsRateLimited(clientKey))
            {
                return Results.StatusCode(StatusCodes.Status429TooManyRequests);
            }

            if (!loginCodes.TryRedeem(request.Code, out var principal))
            {
                loginCodes.RecordFailure(clientKey);
                return Results.Unauthorized();
            }

            loginCodes.ResetFailures(clientKey);
            await ctx.SignInAsync(CookieAuthenticationDefaults.AuthenticationScheme, principal!);
            return Results.Ok();
        }).AllowAnonymous();

        app.MapGet("/auth-status", (ClaimsPrincipal user) =>
        {
            return Results.Ok();
        }).RequireAuthorization();

        app.MapGet("/pianostudio.json", async (ClaimsPrincipal user, AppDbContext db) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            var slots = await db.Slots
                .AsNoTracking()
                .Where(slot => slot.OwnerId == ownerId)
                .ToListAsync();

            return Results.Ok(slots);
        }).RequireAuthorization();

        app.MapGet("/stats", async (ClaimsPrincipal user, AppDbContext db, string? from, string? to, string? exclude) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            var excludedSlotIds = new HashSet<int>();
            if (!string.IsNullOrWhiteSpace(exclude))
            {
                foreach (var part in exclude.Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
                {
                    if (int.TryParse(part, NumberStyles.Integer, CultureInfo.InvariantCulture, out var excludedId))
                    {
                        excludedSlotIds.Add(excludedId);
                    }
                }
            }

            DateOnly? fromDate = null;
            DateOnly? toDate = null;

            if (!string.IsNullOrWhiteSpace(from))
            {
                if (!DateOnly.TryParseExact(from, "yyyy-MM-dd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var parsedFrom))
                {
                    return Results.BadRequest();
                }
                fromDate = parsedFrom;
            }

            if (!string.IsNullOrWhiteSpace(to))
            {
                if (!DateOnly.TryParseExact(to, "yyyy-MM-dd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var parsedTo))
                {
                    return Results.BadRequest();
                }
                toDate = parsedTo;
            }

            if (fromDate.HasValue && toDate.HasValue && fromDate.Value > toDate.Value)
            {
                return Results.BadRequest();
            }

            DateTime? rangeStart = fromDate?.ToDateTime(TimeOnly.MinValue);
            DateTime? rangeEndExclusive = toDate?.ToDateTime(TimeOnly.MinValue).AddDays(1);

            var slots = await db.Slots
                .AsNoTracking()
                .Where(slot => slot.OwnerId == ownerId)
                .ToListAsync();

            var subjectSeconds = new Dictionary<string, double>(StringComparer.OrdinalIgnoreCase);
            var subjectSlotCounts = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
            var subjectDisplayNames = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var weekdaySeconds = new double[7];
            var weekdaySlotCounts = new int[7];
            var hourSeconds = new double[24];
            var hourSlotCounts = new int[24];
            var dayStats = new Dictionary<DateOnly, (double Seconds, int Slots)>();

            var today = DateTime.Today;
            double totalSeconds = 0;
            double pauseSeconds = 0;
            double todaySeconds = 0;
            double longestSessionSeconds = 0;
            var totalSlots = 0;
            DateTime? firstStudy = null;
            DateTime? lastStudy = null;

            foreach (var slot in slots)
            {
                if (slot.ExcludedFromStats || excludedSlotIds.Contains(slot.Id))
                {
                    continue;
                }

                var start = slot.StartDateTime;
                var end = slot.EndDateTime;

                // Clip the slot to the requested date range so every statistic
                // (totals, charts and day buckets) reflects the same period.
                if (rangeStart.HasValue && start < rangeStart.Value)
                {
                    start = rangeStart.Value;
                }
                if (rangeEndExclusive.HasValue && end > rangeEndExclusive.Value)
                {
                    end = rangeEndExclusive.Value;
                }

                var duration = (end - start).TotalSeconds;
                if (duration <= 0)
                {
                    continue;
                }

                if ((slot.Materia ?? string.Empty).Contains("pausa", StringComparison.OrdinalIgnoreCase))
                {
                    pauseSeconds += duration;
                    continue;
                }

                var materia = (slot.Materia ?? string.Empty).Trim();
                var subjectKey = materia.Length == 0 ? "Senza materia" : materia;
                if (!subjectDisplayNames.ContainsKey(subjectKey))
                {
                    subjectDisplayNames[subjectKey] = subjectKey;
                }

                subjectSeconds[subjectKey] = subjectSeconds.GetValueOrDefault(subjectKey) + duration;
                subjectSlotCounts[subjectKey] = subjectSlotCounts.GetValueOrDefault(subjectKey) + 1;

                totalSlots++;
                totalSeconds += duration;
                longestSessionSeconds = Math.Max(longestSessionSeconds, duration);
                if (firstStudy is null || start < firstStudy) firstStudy = start;
                if (lastStudy is null || end > lastStudy) lastStudy = end;

                var startDate = DateOnly.FromDateTime(start);
                var startDayOfWeek = (int)start.DayOfWeek;
                weekdaySlotCounts[startDayOfWeek]++;

                var startDayEntry = dayStats.GetValueOrDefault(startDate);
                dayStats[startDate] = (startDayEntry.Seconds, startDayEntry.Slots + 1);

                // Distribute the slot's time across hour (and day) boundaries so
                // charts reflect when the study actually happened.
                var cursor = start;
                while (cursor < end)
                {
                    var nextHour = cursor.Date.AddHours(cursor.Hour + 1);
                    var next = end < nextHour ? end : nextHour;
                    var segmentSeconds = (next - cursor).TotalSeconds;

                    weekdaySeconds[(int)cursor.DayOfWeek] += segmentSeconds;
                    hourSeconds[cursor.Hour] += segmentSeconds;
                    hourSlotCounts[cursor.Hour]++;

                    var segmentDate = DateOnly.FromDateTime(cursor);
                    var dayEntry = dayStats.GetValueOrDefault(segmentDate);
                    dayStats[segmentDate] = (dayEntry.Seconds + segmentSeconds, dayEntry.Slots);

                    if (cursor.Date == today)
                    {
                        todaySeconds += segmentSeconds;
                    }

                    cursor = next;
                }
            }

            var subjects = subjectSeconds
                .OrderByDescending(entry => entry.Value)
                .Select(entry => new
                {
                    Materia = subjectDisplayNames[entry.Key],
                    Minutes = ToMinutes(entry.Value),
                    Slots = subjectSlotCounts[entry.Key],
                    Percentage = totalSeconds > 0
                        ? Math.Round(entry.Value / totalSeconds * 100, 1)
                        : 0
                })
                .ToList();

            var weekdays = Enumerable.Range(0, 7)
                .Select(day => new
                {
                    DayOfWeek = day,
                    Minutes = ToMinutes(weekdaySeconds[day]),
                    Slots = weekdaySlotCounts[day]
                })
                .ToList();

            var hours = Enumerable.Range(0, 24)
                .Select(hour => new
                {
                    Hour = hour,
                    Minutes = ToMinutes(hourSeconds[hour]),
                    Slots = hourSlotCounts[hour]
                })
                .ToList();

            var days = dayStats
                .OrderBy(entry => entry.Key)
                .Select(entry => new
                {
                    Date = entry.Key.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture),
                    Minutes = ToMinutes(entry.Value.Seconds),
                    Slots = entry.Value.Slots
                })
                .ToList();

            return Results.Ok(new
            {
                Summary = new
                {
                    TotalMinutes = ToMinutes(totalSeconds),
                    TotalSlots = totalSlots,
                    SubjectCount = subjectSeconds.Count,
                    ActiveDays = dayStats.Count(entry => entry.Value.Seconds > 0),
                    AverageSessionMinutes = totalSlots > 0 ? ToMinutes(totalSeconds / totalSlots) : 0,
                    LongestSessionMinutes = ToMinutes(longestSessionSeconds),
                    TodayMinutes = ToMinutes(todaySeconds),
                    PausedMinutes = ToMinutes(pauseSeconds),
                    FirstStudyDate = firstStudy?.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture),
                    LastStudyDate = lastStudy?.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture)
                },
                Subjects = subjects,
                Weekdays = weekdays,
                Hours = hours,
                Days = days
            });
        }).RequireAuthorization();

        app.MapGet("/competition/overview", async (
            ClaimsPrincipal user,
            AppDbContext db,
            IConfiguration configuration) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            await EnsureUserProfileAsync(user, ownerId, db);

            var today = DateTime.Today;
            var monthStart = new DateTime(today.Year, today.Month, 1);
            var monthEnd = monthStart.AddMonths(1);
            var currentMonthKey = MonthKey(monthStart);

            var users = await GetKnownUsersAsync(db, ownerId);
            var profiles = users.ToDictionary(
                appUser => appUser.OwnerId,
                appUser => appUser,
                StringComparer.Ordinal);

            var challenges = await db.Challenges
                .AsNoTracking()
                .Where(challenge =>
                    (challenge.UserAId == ownerId || challenge.UserBId == ownerId) &&
                    challenge.AbandonedAt == null)
                .OrderBy(challenge => challenge.CreatedAt)
                .ToListAsync();

            var challengeSummaries = new List<object>();
            foreach (var challenge in challenges)
            {
                var opponentId = challenge.UserAId == ownerId ? challenge.UserBId : challenge.UserAId;
                if (!profiles.TryGetValue(opponentId, out var opponentProfile))
                {
                    opponentProfile = await GetOrCreateProfileAsync(db, opponentId);
                    profiles[opponentId] = opponentProfile;
                }

                var meStats = await ComputeMonthStatsAsync(db, ownerId, monthStart, monthEnd);
                var opponentStats = await ComputeMonthStatsAsync(db, opponentId, monthStart, monthEnd);

                challengeSummaries.Add(new
                {
                    Id = challenge.Id,
                    Opponent = new
                    {
                        Id = opponentId,
                        DisplayName = opponentProfile.DisplayName,
                        Picture = HasPicture(opponentProfile, configuration),
                    },
                    StartedMonth = challenge.StartMonth,
                    Month = currentMonthKey,
                    Me = meStats,
                    OpponentStats = opponentStats,
                    Winner = CompareWinner(meStats, opponentStats),
                });
            }

            return Results.Ok(new
            {
                CurrentMonth = currentMonthKey,
                Users = users.Select(appUser => new
                {
                    Id = appUser.OwnerId,
                    DisplayName = appUser.DisplayName,
                    Picture = HasPicture(appUser, configuration),
                }).ToList(),
                Challenges = challengeSummaries,
            });
        }).RequireAuthorization();

        app.MapGet("/competition/challenges/{id:int}", async (
            int id,
            ClaimsPrincipal user,
            AppDbContext db,
            IConfiguration configuration) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            await EnsureUserProfileAsync(user, ownerId, db);

            var challenge = await db.Challenges
                .AsNoTracking()
                .FirstOrDefaultAsync(item => item.Id == id &&
                    item.AbandonedAt == null &&
                    (item.UserAId == ownerId || item.UserBId == ownerId));
            if (challenge is null)
            {
                return Results.NotFound();
            }

            var opponentId = challenge.UserAId == ownerId ? challenge.UserBId : challenge.UserAId;
            var opponentProfile = await GetOrCreateProfileAsync(db, opponentId);

            var today = DateTime.Today;
            var monthStart = new DateTime(today.Year, today.Month, 1);
            var monthEnd = monthStart.AddMonths(1);
            var currentMonthKey = MonthKey(monthStart);

            var startMonth = TryParseMonthKey(challenge.StartMonth) ?? monthStart;
            if (startMonth > monthStart)
            {
                startMonth = monthStart;
            }

            var archivedMonths = await db.ChallengeMonths
                .Where(item => item.ChallengeId == challenge.Id)
                .ToListAsync();
            var archivedKeys = archivedMonths
                .Select(item => item.Month)
                .ToHashSet(StringComparer.Ordinal);

            var addedMonths = new List<ChallengeMonth>();
            for (var month = startMonth; month < monthStart; month = month.AddMonths(1))
            {
                var monthKey = MonthKey(month);
                if (archivedKeys.Contains(monthKey))
                {
                    continue;
                }

                var userAStats = await ComputeMonthStatsAsync(
                    db, challenge.UserAId, month, month.AddMonths(1));
                var userBStats = await ComputeMonthStatsAsync(
                    db, challenge.UserBId, month, month.AddMonths(1));
                var snapshot = BuildMonthSnapshot(
                    challenge.Id,
                    monthKey,
                    challenge.UserAId,
                    challenge.UserBId,
                    userAStats,
                    userBStats);
                db.ChallengeMonths.Add(snapshot);
                archivedMonths.Add(snapshot);
                addedMonths.Add(snapshot);
                archivedKeys.Add(monthKey);
            }

            if (addedMonths.Count > 0)
            {
                try
                {
                    await db.SaveChangesAsync();
                }
                catch (DbUpdateException)
                {
                    // Another request archived the same month at the same time.
                    foreach (var addedMonth in addedMonths)
                    {
                        db.Entry(addedMonth).State = EntityState.Detached;
                    }

                    archivedMonths = await db.ChallengeMonths
                        .AsNoTracking()
                        .Where(item => item.ChallengeId == challenge.Id)
                        .ToListAsync();
                }
            }

            var meIsUserA = challenge.UserAId == ownerId;
            var months = new List<object>();

            var currentMe = await ComputeMonthStatsAsync(db, ownerId, monthStart, monthEnd);
            var currentOpponent = await ComputeMonthStatsAsync(db, opponentId, monthStart, monthEnd);
            months.Add(new
            {
                Month = currentMonthKey,
                IsCurrent = true,
                Me = currentMe,
                OpponentStats = currentOpponent,
                Winner = CompareWinner(currentMe, currentOpponent),
                FinalizedAt = (DateTime?)null,
            });

            foreach (var snapshot in archivedMonths
                .Where(item => string.CompareOrdinal(item.Month, currentMonthKey) < 0)
                .OrderByDescending(item => item.Month, StringComparer.Ordinal))
            {
                var userAStats = StatsFromSnapshot(
                    snapshot.UserAMinutes,
                    snapshot.UserASessions,
                    snapshot.UserAActiveDays,
                    snapshot.UserALongestSessionMinutes,
                    snapshot.UserAAverageSessionMinutes);
                var userBStats = StatsFromSnapshot(
                    snapshot.UserBMinutes,
                    snapshot.UserBSessions,
                    snapshot.UserBActiveDays,
                    snapshot.UserBLongestSessionMinutes,
                    snapshot.UserBAverageSessionMinutes);

                var meStats = meIsUserA ? userAStats : userBStats;
                var opponentStats = meIsUserA ? userBStats : userAStats;
                var winner = snapshot.WinnerOwnerId is null
                    ? "tie"
                    : snapshot.WinnerOwnerId == ownerId ? "me" : "opponent";

                months.Add(new
                {
                    Month = snapshot.Month,
                    IsCurrent = false,
                    Me = meStats,
                    OpponentStats = opponentStats,
                    Winner = winner,
                    FinalizedAt = (DateTime?)snapshot.FinalizedAt,
                });
            }

            return Results.Ok(new
            {
                Id = challenge.Id,
                Opponent = new
                {
                    Id = opponentId,
                    DisplayName = opponentProfile.DisplayName,
                    Picture = HasPicture(opponentProfile, configuration),
                },
                StartedMonth = challenge.StartMonth,
                CurrentMonth = currentMonthKey,
                Months = months,
            });
        }).RequireAuthorization();

        app.MapPost("/competition/challenges", async (ChallengeRequest request, ClaimsPrincipal user, AppDbContext db) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            var opponentId = request.OpponentId?.Trim();
            if (string.IsNullOrWhiteSpace(opponentId) ||
                opponentId.Length > 512 ||
                string.Equals(opponentId, ownerId, StringComparison.Ordinal))
            {
                return Results.BadRequest();
            }

            await EnsureUserProfileAsync(user, ownerId, db);

            var opponentExists =
                await db.AppUsers.AnyAsync(appUser => appUser.OwnerId == opponentId) ||
                await db.Slots.AnyAsync(slot => slot.OwnerId == opponentId);
            if (!opponentExists)
            {
                return Results.NotFound();
            }

            await GetOrCreateProfileAsync(db, opponentId);

            var (userAId, userBId) = string.CompareOrdinal(ownerId, opponentId) <= 0
                ? (ownerId, opponentId)
                : (opponentId, ownerId);

            var challenge = await db.Challenges
                .FirstOrDefaultAsync(item =>
                    item.UserAId == userAId &&
                    item.UserBId == userBId &&
                    item.AbandonedAt == null);
            if (challenge is null)
            {
                var today = DateTime.Today;
                challenge = new Challenge
                {
                    UserAId = userAId,
                    UserBId = userBId,
                    StartMonth = MonthKey(new DateTime(today.Year, today.Month, 1)),
                    CreatedAt = DateTime.UtcNow,
                };
                db.Challenges.Add(challenge);
                await db.SaveChangesAsync();
            }

            return Results.Ok(new { Id = challenge.Id });
        }).RequireAuthorization();

        app.MapPost("/competition/challenges/{id:int}/abandon", async (int id, ClaimsPrincipal user, AppDbContext db) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            var challenge = await db.Challenges
                .FirstOrDefaultAsync(item => item.Id == id &&
                    item.AbandonedAt == null &&
                    (item.UserAId == ownerId || item.UserBId == ownerId));
            if (challenge is null)
            {
                return Results.NotFound();
            }

            challenge.AbandonedAt = DateTime.UtcNow;
            challenge.AbandonedByOwnerId = ownerId;
            await db.SaveChangesAsync();

            return Results.Ok(new { Id = challenge.Id });
        }).RequireAuthorization();

        app.MapPost("/slot-exclusion", async (SlotExclusionRequest request, ClaimsPrincipal user, AppDbContext db) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            var slot = await db.Slots
                .FirstOrDefaultAsync(item => item.Id == request.Id && item.OwnerId == ownerId);
            if (slot is null)
            {
                return Results.NotFound();
            }

            slot.ExcludedFromStats = request.Excluded;
            await db.SaveChangesAsync();

            return Results.Ok(new
            {
                slot.Id,
                slot.ExcludedFromStats,
            });
        }).RequireAuthorization();

        app.MapPost("/slot-exclusions/sync", async (SlotExclusionSyncRequest request, ClaimsPrincipal user, AppDbContext db) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            var requestedIds = (request.Ids ?? [])
                .Where(id => id > 0)
                .Distinct()
                .ToList();

            if (requestedIds.Count > 0)
            {
                var slotsToExclude = await db.Slots
                    .Where(slot => slot.OwnerId == ownerId &&
                        requestedIds.Contains(slot.Id) &&
                        !slot.ExcludedFromStats)
                    .ToListAsync();
                foreach (var slot in slotsToExclude)
                {
                    slot.ExcludedFromStats = true;
                }

                if (slotsToExclude.Count > 0)
                {
                    await db.SaveChangesAsync();
                }
            }

            var excludedIds = await db.Slots
                .AsNoTracking()
                .Where(slot => slot.OwnerId == ownerId && slot.ExcludedFromStats)
                .Select(slot => slot.Id)
                .OrderBy(id => id)
                .ToListAsync();

            return Results.Ok(new { ExcludedIds = excludedIds });
        }).RequireAuthorization();

        app.MapPost("/update", async (List<SlotUpdateDto> updatedSlots, ClaimsPrincipal user, AppDbContext db) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
            }

            if (updatedSlots.Any(slot => slot.Id < -1 || slot.Id == 0 ||
                (slot.Deleted && slot.Id == -1)))
            {
                return Results.BadRequest();
            }

            var existingIds = updatedSlots
                .Where(slot => slot.Id != -1)
                .Select(slot => slot.Id)
                .ToList();

            if (existingIds.Distinct().Count() != existingIds.Count)
            {
                return Results.BadRequest();
            }

            var ownedSlots = existingIds.Count == 0
                ? new Dictionary<int, Slot>()
                : await db.Slots
                    .Where(slot => slot.OwnerId == ownerId && existingIds.Contains(slot.Id))
                    .ToDictionaryAsync(slot => slot.Id);

            if (ownedSlots.Count != existingIds.Count)
            {
                // Missing and foreign slots are indistinguishable to the caller.
                return Results.NotFound();
            }

            var createdSlots = new List<(Slot Entity, SlotUpdateDto Dto)>();

            foreach (var updatedSlot in updatedSlots)
            {
                if (updatedSlot.Deleted)
                {
                    db.Slots.Remove(ownedSlots[updatedSlot.Id]);
                    continue;
                }

                if (updatedSlot.Id == -1)
                {
                    var newSlot = new Slot()
                    {
                        StartDateTime = updatedSlot.StartDateTime,
                        EndDateTime = updatedSlot.EndDateTime,
                        Materia = updatedSlot.Materia ?? "",
                        Argomento = updatedSlot.Argomento ?? "",
                        ExcludedFromStats = updatedSlot.ExcludedFromStats ?? false,
                        OwnerId = ownerId
                    };

                    db.Slots.Add(newSlot);
                    createdSlots.Add((newSlot, updatedSlot));

                    continue;
                }

                var slot = ownedSlots[updatedSlot.Id];

                slot.StartDateTime = updatedSlot.StartDateTime;
                slot.EndDateTime = updatedSlot.EndDateTime;
                slot.Materia = updatedSlot.Materia ?? string.Empty;
                slot.Argomento = updatedSlot.Argomento ?? string.Empty;
                if (updatedSlot.ExcludedFromStats.HasValue)
                {
                    slot.ExcludedFromStats = updatedSlot.ExcludedFromStats.Value;
                }
            }

            await db.SaveChangesAsync();

            updatedSlots.RemoveAll(s => s.Deleted);

            foreach (var (entity, dto) in createdSlots)
            {
                dto.Id = entity.Id;
            }

            foreach (var updatedSlot in updatedSlots)
            {
                if (ownedSlots.TryGetValue(updatedSlot.Id, out var slot))
                {
                    updatedSlot.ExcludedFromStats = slot.ExcludedFromStats;
                }
                else if (updatedSlot.Id != -1)
                {
                    updatedSlot.ExcludedFromStats ??= false;
                }
                else
                {
                    updatedSlot.ExcludedFromStats ??= false;
                }
            }

            return Results.Ok(updatedSlots);
        }).RequireAuthorization();

        // app.UseDefaultFiles(new DefaultFilesOptions
        // {
        //     RequestPath = "/pianostudio",
        //     FileProvider = new PhysicalFileProvider(
        //         Path.Combine(app.Environment.ContentRootPath, "static"))
        // });

        // app.UseStaticFiles(new StaticFileOptions
        // {
        //     RequestPath = "/pianostudio",
        //     FileProvider = new PhysicalFileProvider(
        //         Path.Combine(app.Environment.ContentRootPath, "static"))
        // });

        app.MapGet("/login", (HttpContext ctx) =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "login.html");
            var html = InjectBasePath(File.ReadAllText(filePath), ctx.Request.PathBase);

            return Results.Content(html, "text/html; charset=utf-8");
        });
        app.MapGet("/login.css", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "login.css");

            return Results.File(filePath, "text/css");
        });

        // login.css imports these shared stylesheets; the login page is
        // anonymous, so they must be reachable before authentication.
        app.MapGet("/theme.css", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "theme.css");

            return Results.File(filePath, "text/css");
        });

        app.MapGet("/button.css", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "button.css");

            return Results.File(filePath, "text/css");
        });

        app.MapGet("/appearance-init.js", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "appearance-init.js");

            return Results.File(filePath, "application/javascript");
        });

        // // app.MapGet("/pianostudio/login", () =>
        // //     Results.Challenge(
        // //         new AuthenticationProperties
        // //         {
        // //             RedirectUri = "/pianostudio/"
        // //         }));



        app.MapGet("/manifest.json", () =>
        {
            var filePath = Path.Combine(app.Environment.ContentRootPath, "static", "manifest.json");
            return Results.File(filePath, "application/json");
        });

        app.MapGet("/icon.png", () =>
        {
            var filePath = Path.Combine(app.Environment.ContentRootPath, "static", "icon.png");
            return Results.File(filePath, "image/png");
        });

        // app.MapPost("/pianostudio/logout", async (HttpContext ctx) =>
        // {
        //     await ctx.SignOutAsync(CookieAuthenticationDefaults.AuthenticationScheme);
        //     return Results.Ok();
        // });

        app.MapPost("/logout", async ctx =>
        {
            var loginPath = $"{ctx.Request.PathBase}/login";

            if (IsLocal(ctx.User))
            {
                Console.ForegroundColor = ConsoleColor.Yellow;
                Console.WriteLine("Logging out local user");
                Console.ResetColor();
            }
            else
            {
                Console.ForegroundColor = ConsoleColor.Blue;
                Console.WriteLine("Logging out nextcloud user");
                Console.ResetColor();
            }

            await ctx.SignOutAsync(CookieAuthenticationDefaults.AuthenticationScheme);
            ctx.Response.Redirect(loginPath);
        });

        app.MapGet("/{**path}", (string? path, HttpContext ctx) =>
        {
            var requestedPath = string.IsNullOrWhiteSpace(path) ? "index.html" : path;
            var staticRoot = Path.GetFullPath(
                Path.Combine(app.Environment.ContentRootPath, "static"));

            var filePath = Path.GetFullPath(
                Path.Combine(staticRoot, requestedPath));

            // Prevent escaping the static directory
            if (!filePath.StartsWith(staticRoot, StringComparison.OrdinalIgnoreCase))
            {
                return Results.BadRequest();
            }

            if (!File.Exists(filePath))
            {
                var htmlPath = filePath + ".html";
                if (!File.Exists(htmlPath))
                    return Results.NotFound();

                var html = InjectBasePath(File.ReadAllText(htmlPath), ctx.Request.PathBase);
                return Results.Content(html, "text/html; charset=utf-8");
            }

            if (filePath.EndsWith(".html", StringComparison.OrdinalIgnoreCase))
            {
                var html = InjectBasePath(File.ReadAllText(filePath), ctx.Request.PathBase);
                return Results.Content(html, "text/html; charset=utf-8");
            }

            contentTypeProvider.TryGetContentType(filePath, out var contentType);

            return Results.File(filePath, contentType ?? "application/octet-stream");
        }).RequireAuthorization();

        app.Run();
    }
}