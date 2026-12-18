"""Test của vết gõ tiếng Việt trong smoke phát hành (vietnamese_typing.py).

Smoke chỉ đáng tin khi bộ chấm bắt được lỗi: mỗi test dưới đây làm hỏng nhật ký của một host đúng theo một kiểu lỗi
thật (mất sự kiện, gõ đôi, phím bị giữ, chữ đến sai thứ tự) rồi đòi bộ chấm phải đỏ.
"""

import os
import random
import sys
import unicodedata
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import vietnamese_typing as typing  # noqa: E402

SEEDS = range(12)
# (name, windows) của mọi hệ điều hành host mà release smoke chấm.
HOSTS = (("linux", False), ("macos", False), ("windows", True))


def log_text(events):
    """Nhật ký mà app ghi ra cho các sự kiện này."""
    return "".join(typing.step_line(event) + "\n" for event in events)


def perfect_log(items, windows):
    """Nhật ký của một host đúng: mốc của từng kịch bản rồi các sự kiện của nó."""
    return typing.expected_log(typing.trace_steps(items), windows)


class SyllableTest(unittest.TestCase):
    def test_every_syllable_survives_both_methods(self):
        wrong = []
        for initial in typing.INITIALS:
            for rime in typing.RIMES:
                letters, _ = typing.split_syllable(initial + rime)
                for tone in [""] + list(typing.TONES):
                    word = typing.join_syllable(letters, tone)
                    for shown in (word, word.capitalize(), word.upper()):
                        for method in typing.METHODS:
                            keys = typing.encode(shown, method)
                            if typing.compose(keys, method) != shown:
                                wrong.append((shown, method, keys))
        self.assertEqual(wrong[:5], [])

    def test_known_words(self):
        for word, telex, vni in (("tiếng", "tieesng", "tie6ng1"), ("Việt", "Vieejt", "Vie65t"),
                                 ("đường", "dduowngf", "d9uo7ng2"), ("quơ", "quow", "quo7"), ("hòa", "hoaf", "hoa2"),
                                 ("thủy", "thuyr", "thuy3"), ("già", "giaf", "gia2"), ("ưu", "uwu", "u7u")):
            with self.subTest(word=word):
                self.assertEqual(typing.compose(telex, "telex"), word)
                self.assertEqual(typing.compose(vni, "vni"), word)
                self.assertEqual(typing.compose(typing.encode(word, "telex"), "telex"), word)


class LogTest(unittest.TestCase):
    def test_a_correct_host_passes_on_every_seed(self):
        for seed in SEEDS:
            items = typing.scenarios(seed)
            for host, windows in HOSTS:
                with self.subTest(seed=seed, host=host):
                    self.assertEqual(typing.check_log(items, log_text(perfect_log(items, windows)), windows), [])

    def damaged(self, change, kinds=("key", "text")):
        """Đổi một sự kiện ngẫu nhiên (không phải mốc) của nhật ký đúng; bộ chấm phải báo lỗi ở mọi seed."""
        for seed in SEEDS:
            source = random.Random(seed)
            items = typing.scenarios(seed)
            for host, windows in HOSTS:
                events = perfect_log(items, windows)
                places = [index for index, event in enumerate(events)
                          if event[0] in kinds and not (event[0] == "key" and event[1] == typing.MARKER)]
                index = source.choice(places)
                with self.subTest(seed=seed, host=host, event=events[index]):
                    broken = log_text(change(events, index))
                    self.assertNotEqual(typing.check_log(items, broken, windows), [])

    def test_a_lost_event_is_reported(self):
        self.damaged(lambda events, index: events[:index] + events[index + 1:])

    def test_a_doubled_event_is_reported(self):
        self.damaged(lambda events, index: events[:index + 1] + events[index:])

    def test_a_changed_character_is_reported(self):
        self.damaged(lambda events, index: events[:index] + [("text", "?")] + events[index + 1:], ("text",))

    def test_the_lost_tone_is_named(self):
        items = typing.scenarios(0)
        events = perfect_log(items, False)
        index = next(i for i, event in enumerate(events) if event == ("text", "ẹ"))
        events[index] = ("text", "e")
        self.assertIn("the host would type", typing.check_log(items, log_text(events), False)[0])

    def test_no_host_gets_the_stray_release(self):
        # Bộ gõ đã nuốt lần nhấn của phím, nên bộ điều khiển (KeyboardMapper từ upstream v1.7.13) không gửi lần nhả
        # của nó tới host nào. Một host ghi lại lần nhả lạc đó phải bị báo lỗi.
        items = typing.scenarios(0)
        name = "Windows tool, VNI, packet keys, stray key-ups, heartbeats"
        position = next(index for index, item in enumerate(items) if item.name == name)

        def strays(keys):
            """Các lần nhả của phím không đang giữ, theo thứ tự."""
            held, found = set(), []
            for event in keys:
                if event[0] != "key" or event[1] == typing.PACKET:
                    continue
                if event[2]:
                    held.add(event[1])
                elif event[1] in held:
                    held.discard(event[1])
                else:
                    found.append(event)
            return found

        stray = strays(items[position].steps)
        self.assertTrue(stray, "the scenario must hold a release of a key it never pressed")
        for host, windows in HOSTS:
            with self.subTest(host=host):
                self.assertEqual(strays(typing.expected_log(items[position].steps, windows)), [])
                events = perfect_log(items, windows)
                marker = next(index for index, event in enumerate(events) if event[0] == "key"
                              and event[1] == typing.MARKER and event[2] and event[3] == position + 1)
                broken = events[:marker + 2] + [stray[0]] + events[marker + 2:]
                self.assertTrue(any(name in problem for problem in typing.check_log(items, log_text(broken), windows)))

    def test_a_packet_key_that_reaches_a_mac_types_nothing(self):
        # Host macOS bản cũ nhận phím packet mà không gõ được: chữ có dấu phải được báo là mất.
        items = typing.scenarios(0)
        problems = typing.check_log(items, log_text(perfect_log(items, True)), False)
        name = "Windows tool, Telex, packet keys"
        self.assertTrue(any(name in problem and "'Hm nay t , ch ta" in problem for problem in problems), problems[:3])

    def test_a_key_left_held_is_named(self):
        items = typing.scenarios(0)
        events = perfect_log(items, False)
        last_release = max(i for i, event in enumerate(events) if event[0] == "key" and event[1] == typing.SHIFT
                           and not event[2])
        del events[last_release]
        self.assertTrue(any("left held" in problem for problem in typing.check_log(items, log_text(events), False)))

    def test_a_missing_scenario_or_unreadable_log_is_reported(self):
        items = typing.scenarios(0)
        events = perfect_log(items, False)
        marker = next(i for i, event in enumerate(events) if event[:2] == ("key", typing.MARKER) and event[3] == 3)
        for text in ("", log_text(events[:marker]), log_text(events[:marker] + events[marker + 2:]), "key 65\n",
                     "text zz\n", "nonsense\n"):
            with self.subTest(text=text[:20]):
                self.assertNotEqual(typing.check_log(items, text, False), [])


class TraceTest(unittest.TestCase):
    def test_the_trace_depends_only_on_the_seed(self):
        self.assertEqual(typing.trace_text(typing.scenarios(5)), typing.trace_text(typing.scenarios(5)))
        self.assertNotEqual(typing.trace_text(typing.scenarios(5)), typing.trace_text(typing.scenarios(6)))

    def test_the_seed_can_be_replayed(self):
        with mock.patch.dict(os.environ, {typing.SEED_VARIABLE: "41"}):
            self.assertEqual(typing.new_seed(), 41)

    def test_scenarios_cover_tones_and_stay_clear_of_shortcuts(self):
        items = typing.scenarios(0)
        text = unicodedata.normalize("NFD", "".join(scenario.text for scenario in items))
        for mark in (*typing.TONES, *typing.MARKS):
            self.assertIn(mark, text)
        for scenario in items:
            held = {step[1] for step in scenario.steps if step[0] == "key"} & typing.MODIFIERS
            # Ctrl, Alt và phím Windows không có trong vết: driver không được kích phím tắt của app (dán, thoát...).
            self.assertLessEqual(held, {typing.SHIFT}, scenario.name)


if __name__ == "__main__":
    unittest.main()
