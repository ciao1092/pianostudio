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

            });


        builder.Services.AddAuthorization();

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
        app.MapGet("/pianostudio/debug", (HttpRequest req) => new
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

        app.MapGet("/pianostudio/user/oid", (ClaimsPrincipal user) =>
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

        app.MapGet("/pianostudio/user", (ClaimsPrincipal user) =>
        {
            return Results.Ok(new
            {
                UserName = user.Identity?.Name,
                // GivenName = user.FindFirstValue(ClaimTypes.GivenName),
                // Surname = user.FindFirstValue(ClaimTypes.Surname),
                FullName = $"{user.FindFirstValue(ClaimTypes.GivenName)} {user.FindFirstValue(ClaimTypes.Surname)}".Trim(),
                Local = IsLocal(user),
            });
        }).RequireAuthorization();


        // // Configure the HTTP request pipeline.
        // if (app.Environment.IsDevelopment())
        // {
        //     app.MapOpenApi();
        // }

        // This is taken care of by NGINX:
        // app.UseHttpsRedirection();

        app.MapPost("/pianostudio/login", async (LoginRequest request, IConfiguration config, HttpContext ctx) =>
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

        app.MapGet("/pianostudio/login/nextcloud", async () =>
                {
                    return Results.Challenge(
                        new AuthenticationProperties
                        {
                            RedirectUri = "/pianostudio/"
                        }, [OpenIdConnectDefaults.AuthenticationScheme]
                    );
                }).AllowAnonymous();

        app.MapGet("/pianostudio/auth-status", (ClaimsPrincipal user) =>
        {
            return Results.Ok();
        }).RequireAuthorization();

        app.MapGet("/pianostudio/pianostudio.json", async (AppDbContext db) =>
        {
            var slots = await db.Slots.ToListAsync();
            return slots;
        }).RequireAuthorization();

        app.MapPost("/pianostudio/update", async (List<SlotUpdateDto> updatedSlots, AppDbContext db) =>
        {
            var createdSlots = new List<(Slot Entity, SlotUpdateDto Dto)>();

            foreach (var updatedSlot in updatedSlots)
            {
                if (updatedSlot.Deleted)
                {
                    var slotToDelete = await db.Slots.FindAsync(updatedSlot.Id);

                    if (slotToDelete != null)
                    {
                        db.Slots.Remove(slotToDelete);
                    }

                    continue;
                }

                if (updatedSlot.Id == -1)
                {
                    var newSlot = new Slot()
                    {
                        StartDateTime = updatedSlot.StartDateTime,
                        EndDateTime = updatedSlot.EndDateTime,
                        Materia = updatedSlot.Materia ?? "",
                        Argomento = updatedSlot.Argomento ?? ""
                    };

                    db.Slots.Add(newSlot);
                    createdSlots.Add((newSlot, updatedSlot));

                    continue;
                }

                var slot = await db.Slots.FindAsync(updatedSlot.Id);

                if (slot == null)
                {
                    continue;
                }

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

        app.MapGet("/pianostudio/login", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "login.html");

            return Results.File(filePath, "text/html");
        });
        app.MapGet("/pianostudio/login.css", () =>
        {
            var filePath = Path.Combine(
                app.Environment.ContentRootPath,
                "static",
                "login.css");

            return Results.File(filePath, "text/css");
        });

        // // app.MapGet("/pianostudio/login", () =>
        // //     Results.Challenge(
        // //         new AuthenticationProperties
        // //         {
        // //             RedirectUri = "/pianostudio/"
        // //         }));



        app.MapGet("/pianostudio/manifest.json", () =>
        {
            var filePath = Path.Combine(app.Environment.ContentRootPath, "static", "manifest.json");
            return Results.File(filePath, "application/json");
        });

        app.MapGet("/pianostudio/icon.png", () =>
        {
            var filePath = Path.Combine(app.Environment.ContentRootPath, "static", "icon.png");
            return Results.File(filePath, "image/png");
        });

        // app.MapPost("/pianostudio/logout", async (HttpContext ctx) =>
        // {
        //     await ctx.SignOutAsync(CookieAuthenticationDefaults.AuthenticationScheme);
        //     return Results.Ok();
        // });

        app.MapPost("/pianostudio/logout", async ctx =>
        {
            if (IsLocal(ctx.User))
            {
                Console.ForegroundColor = ConsoleColor.Yellow;
                Console.WriteLine("Logging out local user");
                Console.ResetColor();

                await ctx.SignOutAsync(
                    CookieAuthenticationDefaults.AuthenticationScheme,
                    new AuthenticationProperties
                    {
                        RedirectUri = "/pianostudio"
                    });
            }
            else
            {
                Console.ForegroundColor = ConsoleColor.Blue;
                Console.WriteLine("Logging out nextcloud user");
                Console.ResetColor();

                await ctx.SignOutAsync(
                    CookieAuthenticationDefaults.AuthenticationScheme,
                    new AuthenticationProperties
                    {
                        RedirectUri = "/pianostudio"
                    });

                await ctx.SignOutAsync(
                    OpenIdConnectDefaults.AuthenticationScheme,
                    new AuthenticationProperties
                    {
                        RedirectUri = "/pianostudio"
                    });
            }

        });

        app.MapGet("/pianostudio/{**path}", (string path = "index.html") =>
        {
            var staticRoot = Path.GetFullPath(
                Path.Combine(app.Environment.ContentRootPath, "static"));

            var filePath = Path.GetFullPath(
                Path.Combine(staticRoot, path));

            // Prevent escaping the static directory
            if (!filePath.StartsWith(staticRoot, StringComparison.OrdinalIgnoreCase))
            {
                return Results.BadRequest();
            }

            if (!File.Exists(filePath))
            {
                if (!File.Exists(filePath + ".html"))
                    return Results.NotFound();
                return Results.File(filePath + ".html", "text/html");
            }

            contentTypeProvider.TryGetContentType(filePath, out var contentType);

            return Results.File(filePath, contentType ?? "application/octet-stream");
        }).RequireAuthorization();

        app.Run();
    }
}