--!nonstrict
-- Piano di Studio "now" bar widget.
--
-- Shows `[SLOT TITLE] [MM:SS]` while a slot is active, or
-- `[NEXT SLOT TITLE] -[MM:SS]` when the next slot is still upcoming.
-- The schedule is fetched with curl (for the authenticated cookie jar) and
-- countdowns tick locally once per second.

local REFRESH_INTERVAL_MS = 60 * 1000
local REQUEST_TIMEOUT_MS = 15000
local LOGIN_BODY_FILE = "login.json"
local COOKIE_FILE = "cookies.txt"
local SCHEDULE_FILE = "schedule.json"

local slots = {}
local loading = false
local lastAttemptMs = nil
local lastError = nil

local baseUrl = ""
local username = ""
local password = ""

local function readConfig()
  local rawUrl = noctalia.getConfig("url")
  local rawUsername = noctalia.getConfig("username")
  local rawPassword = noctalia.getConfig("password")

  baseUrl = if type(rawUrl) == "string" then noctalia.string.trim(rawUrl) else ""
  username = if type(rawUsername) == "string" then noctalia.string.trim(rawUsername) else ""
  password = if type(rawPassword) == "string" then rawPassword else ""
end

local function normalizeBaseUrl(url)
  local result = url
  while #result > 0 and result:sub(-1) == "/" do
    result = result:sub(1, -2)
  end
  return result
end

local function slotTitle(slot)
  local materia = if type(slot.materia) == "string" then noctalia.string.trim(slot.materia) else ""
  if materia ~= "" then
    return materia
  end
  local argomento = if type(slot.argomento) == "string" then noctalia.string.trim(slot.argomento) else ""
  if argomento ~= "" then
    return argomento
  end
  return "?"
end

-- Luau's os.time(table) interprets its fields as UTC, while Piano di Studio
-- stores naive local wall-clock datetimes. Convert those local fields to an
-- epoch by correcting against the local offset at that date.
local function localDateTimeToEpoch(year, month, day, hour, minute, second)
  local fields = {
    year = year,
    month = month,
    day = day,
    hour = hour,
    min = minute,
    sec = second,
  }
  local targetAsUtc = os.time(fields)
  if not targetAsUtc then
    return nil
  end

  local epoch = targetAsUtc
  for _ = 1, 2 do
    local localTime = os.date("*t", epoch)
    if not localTime then
      return epoch
    end
    local actualAsUtc = os.time({
      year = localTime.year,
      month = localTime.month,
      day = localTime.day,
      hour = localTime.hour,
      min = localTime.min,
      sec = localTime.sec,
    })
    if not actualAsUtc then
      return epoch
    end
    epoch = epoch + (targetAsUtc - actualAsUtc)
  end
  return epoch
end

local function parseDateTimeMs(value)
  if type(value) ~= "string" then
    return nil
  end

  local year, month, day, hour, minute, second =
    value:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)[T ](%d%d):(%d%d):(%d%d)")
  if not year then
    return nil
  end

  local fraction = value:match("^%d%d%d%d%-%d%d%-%d%d[T ]%d%d:%d%d:%d%d%.(%d+)")
  local epoch = localDateTimeToEpoch(
    tonumber(year),
    tonumber(month),
    tonumber(day),
    tonumber(hour),
    tonumber(minute),
    tonumber(second)
  )
  if not epoch then
    return nil
  end

  local extraMs = 0
  if fraction then
    extraMs = tonumber((fraction .. "000"):sub(1, 3)) or 0
  end
  return epoch * 1000 + extraMs
end

local function parseSlots(body)
  local decoded = noctalia.json.decode(body)
  if type(decoded) ~= "table" then
    return nil, noctalia.tr("errors.parse_failed")
  end

  local parsed = {}
  for _, raw in ipairs(decoded) do
    if type(raw) == "table" then
      local startMs = parseDateTimeMs(raw.startDateTime)
      local endMs = parseDateTimeMs(raw.endDateTime)
      if startMs and endMs and endMs > startMs then
        table.insert(parsed, {
          title = slotTitle(raw),
          argomento = if type(raw.argomento) == "string" then noctalia.string.trim(raw.argomento) else "",
          startMs = startMs,
          endMs = endMs,
        })
      end
    end
  end
  return parsed
end

local function findCurrentAndNext(nowMs)
  local current = nil
  local nextSlot = nil

  for _, slot in ipairs(slots) do
    if slot.startMs <= nowMs and nowMs < slot.endMs then
      if current == nil or slot.startMs < current.startMs then
        current = slot
      end
    elseif slot.startMs >= nowMs then
      if nextSlot == nil or slot.startMs < nextSlot.startMs then
        nextSlot = slot
      end
    end
  end

  return current, nextSlot
end

local function formatCountdown(ms)
  local totalSeconds = math.max(0, math.ceil(ms / 1000))
  local hours = math.floor(totalSeconds / 3600)
  local minutes = math.floor((totalSeconds % 3600) / 60)
  local seconds = totalSeconds % 60

  if hours > 0 then
    return string.format("%02d:%02d:%02d", hours, minutes, seconds)
  end
  return string.format("%02d:%02d", minutes, seconds)
end

local function clockTime(ms)
  return os.date("%H:%M", math.floor(ms / 1000))
end

local function render()
  local nowMs = noctalia.nowMs()

  if baseUrl == "" or username == "" or password == "" then
    barWidget.setText("[--:--]")
    barWidget.setTooltip({
      { key = noctalia.tr("title"), value = noctalia.tr("errors.not_configured") },
    })
    return
  end

  local current, nextSlot = findCurrentAndNext(nowMs)
  local text = "[--:--]"
  local tooltip = {}

  if current then
    local remaining = current.endMs - nowMs
    text = `[{current.title}] [{formatCountdown(remaining)}]`

    table.insert(tooltip, { key = noctalia.tr("tooltip.now"), value = current.title })
    if current.argomento ~= "" then
      table.insert(tooltip, { key = noctalia.tr("tooltip.topic"), value = current.argomento })
    end
    table.insert(tooltip, { key = noctalia.tr("tooltip.remaining"), value = formatCountdown(remaining) })
    table.insert(tooltip, { key = noctalia.tr("tooltip.ends"), value = clockTime(current.endMs) })
  elseif nextSlot then
    local wait = nextSlot.startMs - nowMs
    text = `[{nextSlot.title}] -[{formatCountdown(wait)}]`

    table.insert(tooltip, { key = noctalia.tr("tooltip.next"), value = nextSlot.title })
    if nextSlot.argomento ~= "" then
      table.insert(tooltip, { key = noctalia.tr("tooltip.topic"), value = nextSlot.argomento })
    end
    table.insert(tooltip, { key = noctalia.tr("tooltip.starts_in"), value = formatCountdown(wait) })
    table.insert(tooltip, { key = noctalia.tr("tooltip.starts"), value = clockTime(nextSlot.startMs) })
  else
    table.insert(tooltip, { key = noctalia.tr("title"), value = noctalia.tr("tooltip.no_slot") })
  end

  if lastError ~= nil then
    table.insert(tooltip, { key = noctalia.tr("tooltip.error"), value = lastError })
  end

  barWidget.setText(text)
  barWidget.setTooltip(tooltip)
end

local function fail(message)
  loading = false
  lastError = message
  render()
end

local function fetchSchedule(url, cookiePath, schedulePath)
  noctalia.removeFile(schedulePath)

  local started = noctalia.runAsync({
    "curl",
    "-sS",
    "--connect-timeout",
    "5",
    "--max-time",
    "10",
    "-b",
    cookiePath,
    "-o",
    schedulePath,
    "-w",
    "%{http_code}",
    url .. "/pianostudio.json",
  }, function(result)
    noctalia.removeFile(cookiePath)

    if result.timedOut then
      noctalia.removeFile(schedulePath)
      return fail(noctalia.tr("errors.timeout"))
    end

    if result.exitCode ~= 0 then
      noctalia.removeFile(schedulePath)
      local detail = noctalia.string.trim(result.stderr)
      if detail ~= "" then
        return fail(noctalia.tr("errors.network") .. ": " .. detail)
      end
      return fail(noctalia.tr("errors.network"))
    end

    local status = tonumber(noctalia.string.trim(result.stdout)) or 0
    if status ~= 200 then
      noctalia.removeFile(schedulePath)
      return fail(noctalia.tr("errors.schedule_failed", { status = tostring(status) }))
    end

    local body = noctalia.readFile(schedulePath)
    noctalia.removeFile(schedulePath)
    if not body then
      return fail(noctalia.tr("errors.read_failed"))
    end

    local parsed, parseError = parseSlots(body)
    if not parsed then
      return fail(parseError or noctalia.tr("errors.parse_failed"))
    end

    slots = parsed
    loading = false
    lastError = nil
    render()
  end, REQUEST_TIMEOUT_MS)

  if not started then
    noctalia.removeFile(cookiePath)
    noctalia.removeFile(schedulePath)
    fail(noctalia.tr("errors.request_failed"))
  end
end

local function refresh()
  if loading then
    return
  end

  lastAttemptMs = noctalia.nowMs()

  if baseUrl == "" or username == "" or password == "" then
    lastError = noctalia.tr("errors.not_configured")
    render()
    return
  end

  local dir, dirError = noctalia.pluginDataDir()
  if not dir then
    lastError = noctalia.tr("errors.storage")
    if dirError and dirError ~= "" then
      lastError = lastError .. ": " .. dirError
    end
    render()
    return
  end

  local url = normalizeBaseUrl(baseUrl)
  local bodyPath = dir .. "/" .. LOGIN_BODY_FILE
  local cookiePath = dir .. "/" .. COOKIE_FILE
  local schedulePath = dir .. "/" .. SCHEDULE_FILE

  local payload = noctalia.json.encode({ username = username, password = password })
  if not payload then
    lastError = noctalia.tr("errors.request_failed")
    render()
    return
  end

  local wrote, writeError = noctalia.writeFile(bodyPath, payload)
  if not wrote then
    lastError = noctalia.tr("errors.storage")
    if writeError and writeError ~= "" then
      lastError = lastError .. ": " .. writeError
    end
    render()
    return
  end

  noctalia.removeFile(cookiePath)
  loading = true

  local started = noctalia.runAsync({
    "curl",
    "-sS",
    "--connect-timeout",
    "5",
    "--max-time",
    "10",
    "-o",
    "/dev/null",
    "-w",
    "%{http_code}",
    "-c",
    cookiePath,
    "-H",
    "Content-Type: application/json",
    "--data-binary",
    "@" .. bodyPath,
    url .. "/login",
  }, function(result)
    noctalia.removeFile(bodyPath)

    if result.timedOut then
      noctalia.removeFile(cookiePath)
      return fail(noctalia.tr("errors.timeout"))
    end

    if result.exitCode ~= 0 then
      noctalia.removeFile(cookiePath)
      local detail = noctalia.string.trim(result.stderr)
      if detail ~= "" then
        return fail(noctalia.tr("errors.network") .. ": " .. detail)
      end
      return fail(noctalia.tr("errors.network"))
    end

    local status = tonumber(noctalia.string.trim(result.stdout)) or 0
    if status == 401 then
      noctalia.removeFile(cookiePath)
      return fail(noctalia.tr("errors.invalid_credentials"))
    end
    if status ~= 200 then
      noctalia.removeFile(cookiePath)
      return fail(noctalia.tr("errors.login_failed", { status = tostring(status) }))
    end

    fetchSchedule(url, cookiePath, schedulePath)
  end, REQUEST_TIMEOUT_MS)

  if not started then
    noctalia.removeFile(bodyPath)
    noctalia.removeFile(cookiePath)
    fail(noctalia.tr("errors.request_failed"))
  end
end

function update()
  noctalia.setUpdateInterval(1000)

  local nowMs = noctalia.nowMs()
  if not loading and (lastAttemptMs == nil or nowMs - lastAttemptMs >= REFRESH_INTERVAL_MS) then
    refresh()
  end

  render()
end

function onClick()
  noctalia.openSettings()
end

function onIpc(event, _payload)
  if event == "refresh" then
    lastAttemptMs = nil
    refresh()
  end
end

readConfig()
render()
refresh()
