using Microsoft.EntityFrameworkCore;
using pianostudio.Models;

namespace pianostudio.Data;

public class AppDbContext(DbContextOptions<AppDbContext> options) : DbContext(options)
{
	public DbSet<Slot> Slots { get; set; }

	protected override void OnModelCreating(ModelBuilder modelBuilder)
	{
		modelBuilder.Entity<Slot>()
			.Property(slot => slot.OwnerId)
			.HasMaxLength(512)
			.IsRequired();

		modelBuilder.Entity<Slot>()
			.HasIndex(slot => slot.OwnerId);
	}
}
