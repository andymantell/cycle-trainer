#!/usr/bin/env python3
"""tools/draft_notes.py without GitHub: a pull request's "What's new"
words, the next version, and adding lines to a draft only once."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import draft_notes as dn  # noqa: E402


class WhatsNew(unittest.TestCase):
    def test_bullets(self):
        body = ("## Summary\nTechnical words.\n\n## What's new\n<!-- plain words -->\n"
                "- A What's new screen\n- Press W to see it\n  on the profiles screen\n\n## Tests\n- ctest")
        self.assertEqual(dn.whats_new(body), ["A What's new screen", "Press W to see it on the profiles screen"])

    def test_paragraph(self):
        self.assertEqual(dn.whats_new("### What’s new in the game\r\nThe rider leans\r\ninto bends."),
                         ["The rider leans into bends."])

    def test_none(self):
        self.assertEqual(dn.whats_new("## What's new\nNone."), [])
        self.assertEqual(dn.whats_new("## What's new\n-"), [])

    def test_missing_or_empty(self):
        self.assertIsNone(dn.whats_new("## Summary\nStuff"))
        self.assertIsNone(dn.whats_new("## What's new\n<!-- left as the template had it -->\n\n## Tests"))
        self.assertIsNone(dn.whats_new(None))


class Draft(unittest.TestCase):
    prs = [
        {"number": 64, "title": "Kiosk: run the game on the NVIDIA chip", "body": None},
        {"number": 71, "title": "Speed up CI", "body": "## What's new\nNone"},
        {"number": 81, "title": "What's new screen", "body": "## What's new\n- Notes after each update"},
    ]

    def test_new_draft(self):
        body = dn.merge("", self.prs)
        self.assertTrue(body.startswith(dn.HEADER))
        self.assertIn("- Kiosk: run the game on the NVIDIA chip <!-- #64 -->", body)
        self.assertIn("- Notes after each update <!-- #81 -->", body)
        self.assertNotIn("#71", body)

    def test_once_and_edits_kept(self):
        body = dn.merge("", self.prs[:1])
        edited = body.replace("Kiosk: run the game on the NVIDIA chip", "The game runs faster on the Dell")
        again = dn.merge(edited, self.prs)
        self.assertIn("The game runs faster on the Dell <!-- #64 -->", again)
        self.assertNotIn("NVIDIA", again)
        self.assertEqual(again.count("#81"), 1)
        self.assertEqual(dn.merge(again, self.prs), again)

    def test_line_removed_by_hand_but_mark_kept(self):
        body = dn.HEADER + "\n\n<!-- #64 -->\n"
        self.assertNotIn("NVIDIA", dn.merge(body, self.prs))

    def test_next_version(self):
        self.assertEqual(dn.next_version("v0.2.0"), "v0.3.0")
        self.assertEqual(dn.next_version("v1.9.3"), "v1.10.0")
        self.assertEqual(dn.next_version(""), "v0.1.0")


if __name__ == "__main__":
    unittest.main()
