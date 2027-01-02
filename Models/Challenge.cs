using System.Text.Json.Serialization;

namespace pianostudio.Models;

public class Challenge
{
	public int Id { get; set; }
	public required string UserAId { get; set; }
	public required string UserBId { get; set; }
	public required string StartMonth { get; set; }
	public DateTime CreatedAt { get; set; }
	public DateTime? AbandonedAt { get; set; }
	public string? AbandonedByOwnerId { get; set; }
}

public class ChallengeMonth
{
	public int Id { get; set; }
	public int ChallengeId { get; set; }
	public required string Month { get; set; }
	public double UserAMinutes { get; set; }
	public double UserBMinutes { get; set; }
	public int UserASessions { get; set; }
	public int UserBSessions { get; set; }
	public int UserAActiveDays { get; set; }
	public int UserBActiveDays { get; set; }
	public double UserALongestSessionMinutes { get; set; }
	public double UserBLongestSessionMinutes { get; set; }
	public double UserAAverageSessionMinutes { get; set; }
	public double UserBAverageSessionMinutes { get; set; }
	public string? WinnerOwnerId { get; set; }
	public DateTime FinalizedAt { get; set; }
}

public class ChallengeRequest
{
	public string? OpponentId { get; set; }
}

public class CompetitionSubjectDto
{
	public string Materia { get; set; } = string.Empty;
	public double Minutes { get; set; }
}

public class CompetitionStatsDto
{
	public double Minutes { get; set; }
	[JsonIgnore]
	public double Seconds { get; set; }
	public int Sessions { get; set; }
	public int ActiveDays { get; set; }
	public double LongestSessionMinutes { get; set; }
	public double AverageSessionMinutes { get; set; }
	public List<CompetitionSubjectDto> Subjects { get; set; } = [];
}
