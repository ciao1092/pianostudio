using System.Text.Json.Serialization;

namespace pianostudio.Models;

public class Slot
{
	public int Id { get; set; }
	public required DateTime StartDateTime { get; set; }
	public required DateTime EndDateTime { get; set; }
	public required string Materia { get; set; }
	public required string Argomento { get; set; }
	[JsonIgnore]
	public string OwnerId { get; set; } = string.Empty;
}

public class SlotUpdateDto
{
	public int Id { get; set; }
	public DateTime StartDateTime { get; set; }
	public DateTime EndDateTime { get; set; }
	public string? Materia { get; set; }
	public string? Argomento { get; set; }
	public bool Deleted { get; set; } = false;
}