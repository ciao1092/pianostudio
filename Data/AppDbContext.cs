using Microsoft.EntityFrameworkCore;
using pianostudio.Models;

namespace pianostudio.Data;

public class AppDbContext(DbContextOptions<AppDbContext> options) : DbContext(options)
{
	public DbSet<Slot> Slots { get; set; }
}
