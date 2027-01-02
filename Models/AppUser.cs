namespace pianostudio.Models;

public class AppUser
{
	public int Id { get; set; }
	public required string OwnerId { get; set; }
	public required string DisplayName { get; set; }
	public string? PictureUrl { get; set; }
	public DateTime LastSeenAt { get; set; }
}
