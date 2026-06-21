using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.FileProviders;
using pianostudio.Data;

namespace pianostudio;

internal class Program
{

    public static void Main(string[] args)
    {
        var builder = WebApplication.CreateBuilder(args);

        var connectionString = builder.Configuration.GetConnectionString("DefaultConnection");


        // // Add services to the container.
        // // Learn more about configuring OpenAPI at https://aka.ms/aspnet/openapi
        // builder.Services.AddOpenApi();

        builder.Services.AddDbContext<AppDbContext>(options =>
        {
            options.UseMySQL(connectionString!);
        });

        var app = builder.Build();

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

        // app.UseHttpsRedirection();

        app.MapGet("/pianostudio/pianostudio.json", (AppDbContext db) =>
        {
            var slots = db.Slots.ToList();
            return slots;
        });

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