namespace pianostudio.Models;

public class Slot
{
	public required int Id { get; set; }
	public required DateTime StartDateTime { get; set; }
	public required DateTime EndDateTime { get; set; }
	public required string Materia { get; set; }
	public required string Argomento { get; set; }
}
