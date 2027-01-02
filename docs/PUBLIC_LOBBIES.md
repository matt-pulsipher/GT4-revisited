# Community Servers

The first implementation builds on the original proposal by fsanches below. Operators can
[run the shared relay](../engine/gt3r/tools/gt3r-relay/README.md) for all three games.
Use **Online battle → Relay server → Add server** to save an address. Public races appear
only on a selected community relay with discovery enabled. The official relay stays invite-only.
Each host chooses whether to list, and can withdraw the listing while keeping the invite code.
The directory gives guests a temporary listing ID. There is no global server list.

Restricted servers show **Request membership** or **Enter membership invitation**.
Use the 32-character invitation here. A race code works only after admission.
To use your membership in another game, choose **Link membership → Generate link code**.
Select the same server in the other game and enter the code under **Link membership**
within five minutes. Desktop Recomp Launcher includes the private `community/` folder
in save sync. Restoring it restores access for that game. Keep it out of shared backups.

For troubleshooting, choose **Settings → Disc & saves → Export diagnostics**. Review
the contents, then select **Create local ZIP**. The `diagnostics/` folder in the game
data folder gets build and disc details, active mod IDs and versions, selected video
settings and filtered events from available logs. No files are uploaded. Server keys,
logins and raw logs are excluded. You can attach one saved game (game data, garage
and campaign companion when present) or native replay for the open disc (64 MiB
limit). Attachments can include player names. If you shared a backup, give the
operator the public number from **Link membership → Copy key number** so they can
revoke that key and all synced copies. Other linked keys keep working.

Stock servers require all mods for this disc to be disabled. This includes private sessions.
Use **Report player** in the lobby to send a complaint to that server’s operator.

## Original proposal for discussion — opt-in public lobbies

## The problem

I open Online battle on a TV with a controller. I have a compatible disc and time for a race, but I don't know anyone who is playing right now. I can create a session or type a code. Neither tells me whether another driver wants company. When I checked Discord, I found just one invitation and couldn't tell whether the race was still open.

Two people can be looking for a race at the same time, each waiting in a separate lobby. A public invitation should let them find each other without arranging the race elsewhere.

## The smallest useful change

Keep **Create session** invite-only by default. Once in the lobby, the host can choose **List publicly** and confirm that anyone with a compatible game can join. The host can choose **Stop listing** at any time.

Add **Browse public races** beside **Join with code**. Show only compatible, joinable sessions. A row might read *Suzuka · 2 of 6 · Waiting*. Selecting it starts the existing join flow with no typing. If there are no matches, offer **Create session** and explain how to list it.

The existing code still works for friends using a compatible, unmodified client. LAN discovery stays unchanged. Older clients won't advertise or browse automatically.

## Reference implementation and a smaller trial

RetroArch separates room discovery from the connection itself. Its [host announcement loop](https://github.com/libretro/RetroArch/blob/7f9cbc9a882ceb8d51edf1ddccedbf18a7bd3c5e/network/netplay/netplay_frontend.c#L10473-L10478) checks the public announcement setting and [posts room metadata](https://github.com/libretro/RetroArch/blob/7f9cbc9a882ceb8d51edf1ddccedbf18a7bd3c5e/network/netplay/netplay_frontend.c#L9965). The [menu refresh](https://github.com/libretro/RetroArch/blob/7f9cbc9a882ceb8d51edf1ddccedbf18a7bd3c5e/menu/cbs/menu_cbs_ok.c#L8329) requests a list. Libretro’s [Go lobby service](https://github.com/libretro/netplay-lobby-server-go/blob/17fdd8dae59b420a0f0de97fb2ee83f385a9e520/controller/sessioncontroller.go#L54-L62) has separate routes for announcements, listings and tunnels. It [expires stale records](https://github.com/libretro/netplay-lobby-server-go/blob/17fdd8dae59b420a0f0de97fb2ee83f385a9e520/domain/sessiondomain.go#L192-L198).

**Keeping the list fresh.** RetroArch schedules its next announcement [20 seconds](https://github.com/libretro/RetroArch/blob/7f9cbc9a882ceb8d51edf1ddccedbf18a7bd3c5e/network/netplay/netplay_private.h#L44) after a response. The Go service [refreshes an unchanged record instead of creating a duplicate](https://github.com/libretro/netplay-lobby-server-go/blob/17fdd8dae59b420a0f0de97fb2ee83f385a9e520/domain/sessiondomain.go#L101-L126) and [filters the list](https://github.com/libretro/netplay-lobby-server-go/blob/17fdd8dae59b420a0f0de97fb2ee83f385a9e520/domain/sessiondomain.go#L184) using a [60-second cutoff](https://github.com/libretro/netplay-lobby-server-go/blob/17fdd8dae59b420a0f0de97fb2ee83f385a9e520/domain/sessiondomain.go#L14-L15). These are reference values for a trial, not requirements for the GT4 relay.

For a first test, have the client publish only when the host opts in and the grid has space. Refresh every 20 seconds while waiting, withdraw immediately on start, full grid or opt-out, and expire a silent host after 60 seconds. Recheck availability on join. Test that a phone going offline leaves no stale entry after a minute and that refreshing a room never duplicates it.

Could we trial the same UX with a separate, opt-in directory before changing the relay? A host would explicitly publish a regular invitation. A guest would pick a row and the client would pass that invitation to the existing join flow. The directory would handle discovery only. No racing traffic would pass through it. If the directory is down, invite-only play and LAN should still work.

A stock host could opt in by posting their own invite through a small web form. A stock guest could copy it or follow a supported join link. Neither needs a custom build for that path. The in-game list requires client support. Never infer consent from the existence of a relay session.

**Trade-off:** a separate directory cannot verify ownership solely from knowing a code. Treat manually posted listings as unverified, require short expiry and support abuse reports. Removing a listing stops discovery, but anyone who already received the invitation can reuse it while it remains valid. For stronger host control, consider the integrated option below.

## Optional relay integration

The current relay connects players who already have an invitation. A client-only change cannot tell which hosts welcome strangers. Could the shared engine and relay support an optional directory of explicitly listed sessions?

- Advertise directory support before showing the feature. With an older relay, keep today's flow.
- Only the session owner can publish, refresh or remove a listing. Tie it to the live session and expire it if the host disconnects or stops refreshing.
- Use an opaque, short-lived listing ID for selection. Return only the information needed to choose a race and check compatibility. Keep private codes, IP addresses and player identifiers out of browse results.
- Recheck visibility, capacity, game version and disc compatibility when joining. If a race fills or starts, refresh the list and explain what changed.
- Hide full and racing sessions. Restore a listing when the host returns to the lobby only if public visibility remains enabled. Stopping discovery must invalidate outstanding public invitations without kicking existing drivers.
- Bound result sizes and rate-limit publishing, browsing and joining. Reuse normal connection and race handling.

## How to validate a prototype

1. On a test relay, create two compatible sessions. Publish one. A third client sees only that one and joins using a controller.
2. Stop listing while a guest has the browser open. The stale entry cannot be used to join. The original private invite still works.
3. Test a full grid, an incompatible disc, a host crash and a race starting during selection. Verify that stale entries disappear.
4. Test an older client joining by code and a newer client using a relay without discovery support.

## Questions for maintainers

Would you prefer a separate directory trial or opt-in listings on the existing relay? Should the first implementation live in GT3 Revisited's shared networking layer, with a separate GT4 UI change? What operational limits would make a small trial practical?

This proposal covers discovery only. It does not require a new account, a separate website, ranked matchmaking or a dedicated race server.
