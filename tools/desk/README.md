# Desk

A status board on the Kindle for your Macs (up to four): what runs, the queue, free memory, disks, and what waits for your
review. It only shows. The two things you can tap back are **Pause 1 h** and **Seen**.

- `desk.py` runs on the Mac (standard library only) and sends a short text over SSH every 20 seconds.
- `pumpkinos-kindle/desk.sh` on the Kindle is the only command that SSH key may run.
- `apps/Desk` shows it. Home asks whether to switch to it when you plug the Kindle in while the Mac is heard, and, for a Mac you type on,
  when you sit down at it. The question appears on the Home screen only.

No port is opened on the Mac. New: tried in the simulator only, with made-up queue data.

## Set up

1. A key of its own, on the Mac: `ssh-keygen -t ed25519 -f ~/.ssh/desk_kindle -N ""`
2. On the Kindle, add the public key to the authorized keys of its SSH server, **with this in front**, so the key
   can do nothing else (afterwards check that `ssh -i ~/.ssh/desk_kindle -p 2222 root@<kindle> id` does not run `id`):
   `command="sh /mnt/us/pumpkin/desk.sh air",no-port-forwarding,no-pty ssh-ed25519 AAAA...`

   **Several Macs:** each gets a key of its own and a name of its own at the end of the command (`air`, `mini`;
   letters, digits and `-`). The name comes from the Kindle's line, so one Mac cannot write as another. With two or
   more, Desk starts with a list of them.
3. `~/.config/desk/config.json`:

       {"name": "Mac mini", "role": "server", "kindle": "192.0.2.10", "hub": "~/hub",
        "repos": ["~/code/example"], "jobs": ["nightly-digest"],
        "disks": {"Internal disk": "/", "External": "/Volumes/Data"}}

   `role` is `server` for a Mac that works on its own and `terminal` for one you type on.

4. Try it: `python3 desk.py --print`, then `python3 desk.py`.

## What leaves the Mac

The text goes to your own Kindle only. Job names appear only if listed in `jobs` (any other shows as "job"), and only
the repositories in `repos` are looked at. Keep names of customers out of both.

## The queue

`queue()` in `desk.py` reads `queue.json` in the hub directory:

    {"running": {"name": "nightly-digest", "note": "14 of 40 files", "percent": 35},
     "waiting": [{"prio": 2, "name": "nightly-digest", "when": "tonight"}],
     "stuck": [{"name": "nightly-digest", "note": "no output for 40 minutes"}]}

Change that one function to fit your own job runner. **Pause** touches `interactive.stamp` in the hub directory, for
runners that wait while someone is working.
