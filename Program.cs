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

        app.MapGet("/user", (ClaimsPrincipal user) =>
        {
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

        app.MapGet("/user/picture", async (ClaimsPrincipal user, IHttpClientFactory httpClientFactory, HttpContext ctx) =>
        {
            var picture = user.FindFirstValue("picture");
            if (string.IsNullOrWhiteSpace(picture) ||
                !Uri.TryCreate(picture, UriKind.Absolute, out var pictureUri) ||
                (pictureUri.Scheme != Uri.UriSchemeHttp && pictureUri.Scheme != Uri.UriSchemeHttps))
            {
                return Results.NotFound();
            }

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

        app.MapGet("/stats", async (ClaimsPrincipal user, AppDbContext db, string? from, string? to) =>
        {
            var ownerId = GetOwnerId(user);
            if (ownerId is null)
            {
                return Results.Unauthorized();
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
            }

            await db.SaveChangesAsync();

            updatedSlots.RemoveAll(s => s.Deleted);

            foreach (var (entity, dto) in createdSlots)
            {
                dto.Id = entity.Id;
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

        app.MapGet("/bootstrap.css", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "bootstrap.css");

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

        app.MapGet("/bootstrap2.css", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "bootstrap2.css");

            return Results.File(filePath, "text/css");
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
            var rootPath = $"{ctx.Request.PathBase}/";

            if (IsLocal(ctx.User))
            {
                Console.ForegroundColor = ConsoleColor.Yellow;
                Console.WriteLine("Logging out local user");
                Console.ResetColor();

                await ctx.SignOutAsync(CookieAuthenticationDefaults.AuthenticationScheme);
                ctx.Response.Redirect(rootPath);
            }
            else
            {
                Console.ForegroundColor = ConsoleColor.Blue;
                Console.WriteLine("Logging out nextcloud user");
                Console.ResetColor();

                await ctx.SignOutAsync(CookieAuthenticationDefaults.AuthenticationScheme);

                await ctx.SignOutAsync(
                    OpenIdConnectDefaults.AuthenticationScheme,
                    new AuthenticationProperties
                    {
                        RedirectUri = rootPath
                    });

                if (!ctx.Response.HasStarted && ctx.Response.StatusCode == StatusCodes.Status200OK)
                {
                    ctx.Response.Redirect(rootPath);
                }
            }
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