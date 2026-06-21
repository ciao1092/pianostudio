function studyTracker() {
  return {
    schedule: [],
    currentSlot: null,
    nextSlot: null,
    currentDate: "",
    currentTime: "",
    remainingTime: "",

    async init() {
      await this.loadSchedule();

      this.update();

      setInterval(() => {
        this.update();
      }, 1000);
    },

    async loadSchedule() {
      const response = await fetch("pianostudio.json");
      this.schedule = await response.json();
      this.schedule.sort(
        (a, b) => new Date(a.startDateTime) - new Date(b.startDateTime),
      );
    },

    update() {
      const now = new Date();

      this.currentDate = now.toLocaleDateString("it-IT", {
        weekday: "long",
        year: "numeric",
        month: "long",
        day: "numeric",
      });

      this.currentTime = now.toLocaleTimeString("it-IT");

      this.currentSlot =
        this.schedule.find((slot) => {
          const start = new Date(slot.startDateTime);
          const end = new Date(slot.endDateTime);

          return now >= start && now < end;
        }) ?? null;

      this.nextSlot =
        this.schedule.find((slot) => {
          return new Date(slot.startDateTime) > now;
        }) ?? null;

      if (this.currentSlot) {
        const remaining = Math.floor(
          (new Date(this.currentSlot.endDateTime) - now) / 1000,
        );

        this.remainingTime = this.formatDuration(Math.max(0, remaining));
      }
    },

    formatRange(slot) {
      const start = new Date(slot.startDateTime);
      const end = new Date(slot.endDateTime);

      return `${start.toLocaleTimeString("it-IT", {
        hour: "2-digit",
        minute: "2-digit",
      })} - ${end.toLocaleTimeString("it-IT", {
        hour: "2-digit",
        minute: "2-digit",
      })}`;
    },

    formatDuration(seconds) {
      const h = Math.floor(seconds / 3600);
      const m = Math.floor((seconds % 3600) / 60);
      const s = seconds % 60;

      const parts = [];

      if (h) parts.push(`${h}h`);
      if (m) parts.push(`${m}m`);

      parts.push(`${s}s`);

      return parts.join(" ");
    },
  };
}
