# Piano di Studio Now (Noctalia v5 plugin)

A Noctalia bar widget showing the current or next slot from a
[Piano di Studio](../) instance.

- **Active slot:** `[SLOT TITLE] [MM:SS]` with the time remaining.
- **No active slot:** `[NEXT SLOT TITLE] -[MM:SS]` with the time before the
  next slot starts.

When a countdown is at least one hour, the time is shown as `HH:MM:SS`.
The slot title is `materia` (falling back to `argomento` when empty).

## Settings

Configure these in Noctalia under **Settings -> Plugins -> Piano di Studio Now**
(or with left-click on the widget):

| Setting | Default | Description |
| --- | --- | --- |
| `url` | `https://ccond.net/pianostudio/` | Base URL, including the `/pianostudio` path |
| `username` | `admin` | Local Piano di Studio username |
| `password` | `""` | Local Piano di Studio password (stored as a secret setting) |

## Install / enable

The plugin lives in `now/` at the repository root and can be added as a local
path source:

```sh
noctalia msg plugins source add pianostudio path /path/to/pianostudio
noctalia msg plugins enable ciao1092/now
```

Then add the **Piano di Studio Now** widget to a bar.

Alternatively copy the directory directly to Noctalia's local plugin folder:

```sh
mkdir -p ~/.local/share/noctalia/plugins
cp -r now ~/.local/share/noctalia/plugins/now
noctalia msg plugins enable ciao1092/now
```

## How it works

The plugin logs in through `POST <url>/login` and fetches
`GET <url>/pianostudio.json` with `curl`, keeping the session cookie in a
temporary jar under Noctalia's plugin data directory. The schedule is
refreshed every 60 seconds while the countdown ticks locally every second.
`curl` must be installed.

The widget accepts an IPC refresh event:

```sh
noctalia msg plugin ciao1092/now:now focused refresh
```
