#!/usr/bin/env python3
"""Tests for desk.py and pumpkinos-kindle/desk.sh. Everything here is made up."""
import json, os, subprocess, tempfile, time, unittest
import desk

HERE = os.path.dirname(os.path.abspath(__file__))


class Desk(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.mkdtemp()
        with open(self.t + "/queue.json", "w") as f:
            json.dump({"running": {"name": "digest", "note": "14 of 40 files", "percent": 35},
                       "waiting": [{"prio": 1, "name": "secret-client-job", "when": "when quiet"}],
                       "stuck": [{"name": "digest", "note": "no output | 40 min\nsince"}]}, f)
        self.cfg = dict(desk.DEFAULTS, hub=self.t, jobs=["digest"])
        self.st = desk.State(self.t + "/state.json")

    def lines(self):
        return [l.split("|") for l in desk.status(self.cfg, self.st, time.time()).splitlines()]

    def test_only_allowed_job_names_and_clean_fields(self):
        out = self.lines()
        self.assertNotIn("secret-client-job", str(out))
        self.assertIn(["q", "1", "job", "when quiet"], out)
        w = [l for l in out if l[0] == "w"][0]
        self.assertEqual(w[2:], ["STUCK", "digest", "no output 40 min since"])

    def test_seen_hides_and_other_words_do_nothing(self):
        ident = [l for l in self.lines() if l[0] == "w"][0][1]
        self.st.take("seen ../../x\nrm -rf /\nseen " + ident + "\n", 1000)
        self.assertEqual(self.st.d["seen"], [ident])
        self.assertFalse([l for l in self.lines() if l[0] == "w"])

    def test_pause_and_resume(self):
        self.st.take("pause 60", time.time())
        self.assertIn("pause", [l[0] for l in self.lines()])
        self.st.take("resume", time.time())
        self.assertNotIn("pause", [l[0] for l in self.lines()])

    def test_one_arrival_per_visit(self):
        self.st.presence(5, 10000)
        self.st.presence(5, 10100)
        self.assertEqual(self.st.d["arrived"], 10000)
        self.st.presence(5, 10900)
        self.assertEqual(self.st.d["arrived"], 10900)

    def test_size_limit_keeps_whole_lines(self):
        with open(self.t + "/queue.json", "w") as f:
            json.dump({"stuck": [{"name": "digest", "note": "x" * 60 + str(i)} for i in range(200)]}, f)
        out = desk.status(self.cfg, self.st, time.time())
        self.assertLessEqual(len(out), 2800)
        self.assertTrue(out.endswith("\n"))

    def test_receiver(self):
        card = self.t + "/root/vfs/app_card/PALM"
        os.makedirs(card + "/Desk/devices/mac")
        env = dict(os.environ, DESK_ROOT=self.t + "/root", DESK_RUN=self.t + "/none", DESK_TEST="1")
        sh = ["sh", HERE + "/../../pumpkinos-kindle/desk.sh"]
        with open(card + "/Desk/devices/mac/reply", "w") as f:
            f.write("pause 60\n")
        p = subprocess.run(sh, input="mac|A|quiet\n", env=env, capture_output=True, text=True)
        self.assertEqual(p.stdout, "idle\npause 60\n")
        self.assertEqual(open(card + "/Desk/devices/mac/status").read(), "mac|A|quiet\n")
        p = subprocess.run(sh, input="", env=env, capture_output=True, text=True)
        self.assertEqual(p.stdout, "idle\n")
        self.assertEqual(open(card + "/Desk/devices/mac/status").read(), "mac|A|quiet\n")

        # the name comes from the key's line, and cannot climb out
        for arg, folder in (("mini", "mini"), ("../../x", "x"), ("", "mac")):
            subprocess.run(sh + [arg], input="mac|M|quiet\n", env=env, capture_output=True, text=True)
            self.assertEqual(open(card + "/Desk/devices/" + folder + "/status").read(), "mac|M|quiet\n")
        self.assertEqual(sorted(os.listdir(card + "/Desk/devices")), ["mac", "mini", "x"])

    def test_role(self):
        self.assertEqual(self.lines()[0][3], "terminal")
        self.cfg["role"] = "server"
        self.assertEqual(self.lines()[0][3], "server")


if __name__ == "__main__":
    unittest.main()
