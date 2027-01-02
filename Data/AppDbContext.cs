using Microsoft.EntityFrameworkCore;
using pianostudio.Models;

namespace pianostudio.Data;

public class AppDbContext(DbContextOptions<AppDbContext> options) : DbContext(options)
{
	public DbSet<Slot> Slots { get; set; }
	public DbSet<AppUser> AppUsers { get; set; }
	public DbSet<Challenge> Challenges { get; set; }
	public DbSet<ChallengeMonth> ChallengeMonths { get; set; }

	protected override void OnModelCreating(ModelBuilder modelBuilder)
	{
		modelBuilder.Entity<Slot>()
			.Property(slot => slot.OwnerId)
			.HasMaxLength(512)
			.IsRequired();

		modelBuilder.Entity<Slot>()
			.HasIndex(slot => slot.OwnerId);

		modelBuilder.Entity<Slot>()
			.Property(slot => slot.ExcludedFromStats)
			.HasDefaultValue(false);

		modelBuilder.Entity<AppUser>()
			.Property(appUser => appUser.OwnerId)
			.HasMaxLength(512)
			.IsRequired();

		modelBuilder.Entity<AppUser>()
			.Property(appUser => appUser.DisplayName)
			.HasMaxLength(256)
			.IsRequired();

		modelBuilder.Entity<AppUser>()
			.Property(appUser => appUser.PictureUrl)
			.HasMaxLength(1024);

		modelBuilder.Entity<AppUser>()
			.HasIndex(appUser => appUser.OwnerId)
			.IsUnique();

		modelBuilder.Entity<Challenge>()
			.Property(challenge => challenge.UserAId)
			.HasMaxLength(512)
			.IsRequired();

		modelBuilder.Entity<Challenge>()
			.Property(challenge => challenge.UserBId)
			.HasMaxLength(512)
			.IsRequired();

		modelBuilder.Entity<Challenge>()
			.Property(challenge => challenge.StartMonth)
			.HasMaxLength(7)
			.IsRequired();

		modelBuilder.Entity<Challenge>()
			.Property(challenge => challenge.AbandonedByOwnerId)
			.HasMaxLength(512);

		modelBuilder.Entity<Challenge>()
			.HasIndex(challenge => new { challenge.UserAId, challenge.UserBId });

		modelBuilder.Entity<Challenge>()
			.HasIndex(challenge => challenge.UserBId);

		modelBuilder.Entity<Challenge>()
			.HasIndex(challenge => challenge.AbandonedAt);

		modelBuilder.Entity<ChallengeMonth>()
			.Property(challengeMonth => challengeMonth.Month)
			.HasMaxLength(7)
			.IsRequired();

		modelBuilder.Entity<ChallengeMonth>()
			.Property(challengeMonth => challengeMonth.WinnerOwnerId)
			.HasMaxLength(512);

		modelBuilder.Entity<ChallengeMonth>()
			.HasIndex(challengeMonth => new { challengeMonth.ChallengeId, challengeMonth.Month })
			.IsUnique();

		modelBuilder.Entity<ChallengeMonth>()
			.HasOne<Challenge>()
			.WithMany()
			.HasForeignKey(challengeMonth => challengeMonth.ChallengeId)
			.OnDelete(DeleteBehavior.Cascade);
	}
}
