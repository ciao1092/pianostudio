using System.Security.Claims;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.Authentication.Cookies;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.FileProviders;
using pianostudio.Data;
using pianostudio.Models;

namespace pianostudio;

internal class Program
{

    public static void Main(string[] args)
    {
        var builder = WebApplication.CreateBuilder(args);

        var connectionString = builder.Configuration.GetConnectionString("DefaultConnection");


        builder.Services
            .AddAuthentication(CookieAuthenticationDefaults.AuthenticationScheme)
            .AddCookie(options =>
            {
                options.LoginPath = "/pianostudio/login.html";
                options.Cookie.Name = "pianostudio-auth";

                options.Events.OnRedirectToLogin = context =>
                {
                    context.Response.StatusCode = StatusCodes.Status401Unauthorized;
                    return Task.CompletedTask;
                };

                options.Events.OnRedirectToAccessDenied = context =>
                {
                    context.Response.StatusCode = StatusCodes.Status403Forbidden;
                    return Task.CompletedTask;
                };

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

        app.UseAuthentication();
        app.UseAuthorization();

        app.Use(async (context, next) =>
        {
            context.Response.Headers.CacheControl = "no-store, no-cache, must-revalidate, max-age=0";
            context.Response.Headers.Pragma = "no-cache";
            context.Response.Headers.Expires = "0";

            await next();
        });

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

            if (request.Username != username || request.Password != password) return Results.Unauthorized();

            var claims = new[]
            {
                new Claim(ClaimTypes.Name, username!)
            };

            var identity = new ClaimsIdentity(claims, CookieAuthenticationDefaults.AuthenticationScheme);
            await ctx.SignInAsync(CookieAuthenticationDefaults.AuthenticationScheme, new ClaimsPrincipal(identity));

            return Results.Ok();
        });

        app.MapGet("/pianostudio/auth-status", (ClaimsPrincipal user) =>
        {
            return Results.Ok();
        }).RequireAuthorization();

        app.MapGet("/pianostudio/pianostudio.json", async (AppDbContext db) =>
        {
            var slots = await db.Slots.ToListAsync();
            return slots;
        });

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

        app.UseDefaultFiles(new DefaultFilesOptions
        {
            RequestPath = "/pianostudio",
            FileProvider = new PhysicalFileProvider(
        Path.Combine(app.Environment.ContentRootPath, "static"))
        });

        app.UseStaticFiles(new StaticFileOptions
        {
            RequestPath = "/pianostudio",
            FileProvider = new PhysicalFileProvider(
                Path.Combine(app.Environment.ContentRootPath, "static"))
        });


        app.Run();
    }
}