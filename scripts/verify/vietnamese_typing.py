"""Vết gõ tiếng Việt cho smoke phát hành: sinh phím và chữ như khi người dùng gõ thật, rồi chấm nhật ký của host.

release_smoke.py đặt vết (trace_text) vào hồ sơ của bên điều khiển. App đẩy từng bước vào đúng hàng đợi của lớp
bắt phím, nên vết đi qua trọn đường thật: gộp trạng thái phím, chọn đường cho chữ, khung nhị phân, mạng, luồng nhận
input của host, tới thiết bị chỉ ghi lại. Không phím nào được tiêm vào hệ điều hành. check_log so nhật ký đó theo
hai cách độc lập:
  - từng sự kiện phải đúng như expected_log dự đoán, không thừa, không thiếu, và không phím nào còn bị giữ;
  - văn bản mà một ô soạn thảo dựng được từ nhật ký (Editor) phải đúng câu mẫu, kể cả dấu thanh.

Các cách gõ lấy từ cách bộ gõ làm việc:
  - bộ gõ nằm ở máy host: bên điều khiển gửi phím thô Telex hoặc VNI, host tự ghép;
  - bộ gõ kiểu Unikey, OpenKey ở máy điều khiển: xoá lùi rồi gõ lại phần đã đổi, bằng phím packet (Windows) hoặc
    bằng chuỗi Unicode (macOS);
  - bàn phím Vietnamese có sẵn của Windows: nguyên âm có mũ hoặc móc, rồi dấu thanh là ký tự tổ hợp riêng;
  - bộ gõ có vùng soạn (marked text): cả cụm từ tới một lần; phím chết: một ký tự đã ghép.

Mọi câu đều là câu mẫu tự đặt. Các hàm ở đây là mô hình để kiểm thử, không phải bộ gõ.
"""

from __future__ import annotations

import os
import random
import re
import secrets
import unicodedata
from dataclasses import dataclass, field

TRACE_FILE = "typing-trace.txt"
LOG_FILE = "typing-log.txt"
SEED_VARIABLE = "CROSSDESK_TYPING_SEED"

SENTENCES = (
    "Hôm nay trời đẹp, chúng ta đi dạo quanh hồ nhé.",
    "Đường phố Huế về đêm rất yên tĩnh.",
    "Nghiêng nghiêng bóng nước, lững lờ mây trôi.",
    "Quyển sách ấy của người thủ thư.",
)

BACKSPACE, ENTER, SHIFT, CAPS_LOCK, PACKET = 0x08, 0x0D, 0xA0, 0x14, 0xE7
# F24 không có trên bàn phím thường và không câu mẫu nào dùng: mỗi lần nhấn mở một kịch bản, mã quét là số thứ tự.
MARKER = 0x87
MODIFIERS = {0x10, 0x11, 0x12, 0x5B, 0x5C, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5}

# Bàn phím US: ký tự -> (mã phím ảo, mã quét set 1).
US_KEYS = {" ": (0x20, 0x39), "\b": (BACKSPACE, 0x0E), "\n": (ENTER, 0x1C), ",": (0xBC, 0x33), ".": (0xBE, 0x34),
           "'": (0xDE, 0x28)}
for _row, _first_scan in (("1234567890", 0x02), ("qwertyuiop", 0x10), ("asdfghjkl", 0x1E), ("zxcvbnm", 0x2C)):
    for _index, _char in enumerate(_row):
        US_KEYS[_char] = (ord(_char.upper()), _first_scan + _index)
SCAN_CODES = {vk: scan for vk, scan in US_KEYS.values()} | {SHIFT: 0x2A, CAPS_LOCK: 0x3A}
US_CHARACTERS = {vk: char for char, (vk, _) in US_KEYS.items()}

# ---- Âm tiết tiếng Việt ----

CIRCUMFLEX, BREVE, HORN = "̂", "̆", "̛"
MARKS = (CIRCUMFLEX, BREVE, HORN)
TONES = {"́": "s", "̀": "f", "̉": "r", "̃": "x", "̣": "j"}
VOWELS = set("aeiouy")
VNI_TONES = dict(zip("sfrxj", "12345"))
VNI_MARKS = {CIRCUMFLEX: "6", HORN: "7", BREVE: "8"}
METHODS = ("telex", "vni")

INITIALS = ("", "b", "c", "ch", "d", "đ", "g", "gh", "gi", "h", "kh", "l", "m", "n", "ng", "ngh", "nh", "ph", "qu",
            "r", "s", "t", "th", "tr", "v", "x")
# Không có "uơ" ("thuở"): Telex gõ nó giống hệt "ươ", nên kết quả tuỳ bộ gõ.
RIMES = ("a", "ai", "an", "anh", "ao", "au", "ay", "am", "ang", "ăn", "ăng", "ăm", "â", "ân", "âu", "ây", "âng", "e",
         "en", "eo", "ê", "ên", "êu", "ênh", "i", "in", "inh", "ia", "iên", "iêng", "iêu", "iu", "o", "oa", "oai",
         "oan", "oang", "oi", "on", "ong", "oe", "ô", "ôi", "ôn", "ông", "ơ", "ơi", "ơn", "u", "ua", "ui", "un", "ung",
         "uê", "uy", "uyên", "uyu", "uân", "uôi", "uôn", "uông", "ư", "ưa", "ưng", "ưi", "ươi", "ươn", "ương", "ươu",
         "ưu", "y", "yên", "yêu")


@dataclass
class Letter:
    base: str
    mark: str = ""


def split_syllable(word):
    """Âm tiết -> (danh sách Letter giữ hoa thường, dấu thanh hoặc chuỗi rỗng). đ là chữ d mang dấu "đ"."""
    letters, tone = [], ""
    for char in unicodedata.normalize("NFD", word):
        if char in TONES:
            tone = char
        elif char in MARKS:
            letters[-1].mark = char
        elif char in "đĐ":
            letters.append(Letter("D" if char == "Đ" else "d", "đ"))
        else:
            letters.append(Letter(char))
    return letters, tone


def tone_position(letters):
    """Vị trí nguyên âm mang dấu thanh (kiểu cũ: hòa, thủy); None khi không có nguyên âm."""
    bases = "".join(letter.base.lower() for letter in letters)
    start = 0
    if bases.startswith("qu") or (bases.startswith("gi") and len(bases) > 2 and bases[2] in VOWELS):
        start = 2
    vowels = []
    for index in range(start, len(letters)):
        if bases[index] in VOWELS:
            vowels.append(index)
        elif vowels:
            break
    if not vowels:
        return None
    marked = [index for index in vowels if letters[index].mark in MARKS]
    if marked:
        return marked[-1]
    if len(vowels) == 1:
        return vowels[0]
    if len(vowels) == 2:
        return vowels[1] if vowels[1] + 1 < len(letters) else vowels[0]
    return vowels[1]


def join_syllable(letters, tone):
    position = tone_position(letters) if tone else None
    out = ""
    for index, letter in enumerate(letters):
        if letter.mark == "đ":
            out += "Đ" if letter.base.isupper() else "đ"
        else:
            out += letter.base + letter.mark
        if index == position:
            out += tone
    return unicodedata.normalize("NFC", out)


def encode(word, method):
    """Các phím người dùng bấm cho một âm tiết: dấu phụ ngay sau chữ, dấu thanh ở cuối."""
    letters, tone = split_syllable(word)
    keys = ""
    for index, letter in enumerate(letters):
        keys += letter.base
        following = letters[index + 1] if index + 1 < len(letters) else None
        # "ươ": một phím móc sau chữ o đánh dấu cả hai.
        if letter.mark == HORN and letter.base in "uU" and following and following.mark == HORN:
            continue
        if not letter.mark:
            continue
        if method == "vni":
            keys += "9" if letter.mark == "đ" else VNI_MARKS[letter.mark]
        else:
            key = "w" if letter.mark in (HORN, BREVE) else letter.base.lower()
            keys += key.upper() if letter.base.isupper() and word.isupper() else key
    if tone:
        key = TONES[tone]
        keys += VNI_TONES[key] if method == "vni" else key.upper() if word.isupper() and len(word) > 1 else key
    return keys


def apply_mark(letters, key, method):
    """Thử coi phím là dấu phụ cho chữ vừa gõ; trả về True khi đúng là vậy."""
    if not letters:
        return False
    last = letters[-1]
    base = last.base.lower()
    if last.mark:
        return False
    if method == "telex":
        if key == "d" and base == "d" and len(letters) == 1:
            last.mark = "đ"
        elif key in "aeo" and key == base:
            last.mark = CIRCUMFLEX
        elif key == "w" and base in "aou":
            last.mark = BREVE if base == "a" else HORN
        else:
            return False
    elif key == "9" and base == "d":
        last.mark = "đ"
    elif key == "6" and base in "aeo":
        last.mark = CIRCUMFLEX
    elif key == "7" and base in "ou":
        last.mark = HORN
    elif key == "8" and base == "a":
        last.mark = BREVE
    else:
        return False
    # "uo" rồi phím móc thành "ươ", trừ khi u thuộc phụ âm đầu "qu".
    before = "".join(letter.base.lower() for letter in letters[:-1])
    if last.mark == HORN and base == "o" and before.endswith("u") and before != "qu" and not letters[-2].mark:
        letters[-2].mark = HORN
    return True


def compose(keys, method):
    """Chữ mà bộ gõ hiện sau khi nhận chuỗi phím này (đủ cho chuỗi do encode sinh và mọi tiền tố của nó)."""
    tones = {key: mark for mark, key in TONES.items()}
    if method == "vni":
        tones = {VNI_TONES[key]: mark for key, mark in tones.items()}
    letters, tone = [], ""
    for char in keys:
        key = char.lower()
        if key in tones and tone_position(letters) is not None:
            tone = tones[key]
        elif not apply_mark(letters, key, method):
            letters.append(Letter(char))
    return join_syllable(letters, tone)


def random_syllable(source):
    letters, _ = split_syllable(source.choice(INITIALS) + source.choice(RIMES))
    return join_syllable(letters, source.choice([""] + list(TONES)))


def words_and_gaps(sentence):
    return re.findall(r"\w+|\W", sentence)


# ---- Sinh vết ----

def utf16_units(text):
    data = text.encode("utf-16-le")
    return [data[index] | data[index + 1] << 8 for index in range(0, len(data), 2)]


class Typist:
    """Ghi các bước một người gõ tạo ra ở lớp bắt phím. Bước là tuple ("key", mã, nhấn, mã quét) hoặc (tên, ...)."""

    def __init__(self, scan_codes=True, rollover=False, heartbeats=False):
        self.steps = []
        self.scan_codes = scan_codes  # Windows bắt được mã quét; macOS để 0 và bộ điều khiển tự điền.
        self.rollover = rollover      # Nhấn phím sau trước khi nhả phím trước, như người gõ nhanh.
        self.heartbeats = heartbeats
        self.pending = None
        self.shift_held = False

    def key(self, vk, down, scan=None):
        if scan is None:
            scan = SCAN_CODES[vk] if self.scan_codes else 0
        self.steps.append(("key", vk, down, scan))
        if self.heartbeats:
            self.steps.append(("heartbeat",))

    def settle(self):
        """Nhả phím còn giữ vì gõ gối."""
        if self.pending is not None:
            self.key(self.pending, False)
            self.pending = None

    def tap(self, vk):
        if self.pending == vk:
            self.settle()
        self.key(vk, True)
        self.settle()
        if self.rollover:
            self.pending = vk
        else:
            self.key(vk, False)

    def shift(self, down):
        self.settle()
        self.key(SHIFT, down)
        self.shift_held = down

    def char(self, char):
        vk = US_KEYS[char.lower()][0]
        shifted = char.isupper() and not self.shift_held
        if shifted:
            self.settle()
            self.key(SHIFT, True)
        self.tap(vk)
        if shifted:
            self.settle()
            self.key(SHIFT, False)

    def chars(self, text):
        for char in text:
            self.char(char)

    def text(self, text):
        self.settle()
        self.steps.append(("text", text))

    def packets(self, text):
        """Chữ do SendInput(KEYEVENTF_UNICODE) của bộ gõ Windows sinh ra: mỗi đơn vị UTF-16 một lần nhấn, nhả."""
        self.settle()
        for unit in utf16_units(text):
            self.key(PACKET, True, unit)
            self.key(PACKET, False, unit)

    def event(self, name):
        self.settle()
        self.steps.append((name,))


def type_raw(typist, sentence, method):
    for part in words_and_gaps(sentence):
        typist.chars(encode(part, method) if part.isalpha() else part)
    typist.settle()


def type_with_tool(typist, sentence, method, send, stray_key_up=False):
    """Bộ gõ ở máy điều khiển: phím chỉ nối thêm chữ thì đi thẳng, phím đổi chữ thì bị nuốt, xoá lùi rồi gõ lại."""
    for part in words_and_gaps(sentence):
        if not part.isalpha():
            typist.chars(part)
            continue
        keys, shown = "", ""
        for key in encode(part, method):
            keys += key
            wanted = compose(keys, method)
            if wanted == shown + key:
                typist.char(key)
            else:
                kept = len(os.path.commonprefix([shown, wanted]))
                for _ in shown[kept:]:
                    typist.tap(BACKSPACE)
                send(wanted[kept:])
                if stray_key_up:
                    # Có bộ gõ chỉ nuốt lần nhấn, để lọt lần nhả của phím gốc.
                    typist.key(US_KEYS[key.lower()][0], False)
            shown = wanted
    typist.settle()


def type_with_layout(typist, sentence):
    """Bàn phím Vietnamese của Windows: chữ có mũ, móc là một phím; dấu thanh là ký tự tổ hợp sau nguyên âm."""
    for char in sentence:
        decomposed = unicodedata.normalize("NFD", char)
        tone = next((part for part in decomposed if part in TONES), "")
        base = unicodedata.normalize("NFC", decomposed.replace(tone, "")) if tone else char
        if base.lower() in US_KEYS:
            typist.char(base)
        else:
            typist.text(base)
        if tone:
            typist.text(tone)
    typist.settle()


@dataclass
class Scenario:
    name: str
    typist: Typist
    text: str
    method: str = ""  # Bộ gõ của máy host; rỗng khi host không ghép gì.
    steps: list = field(init=False)

    def __post_init__(self):
        self.steps = self.typist.steps


def scenarios(seed):
    """Toàn bộ kịch bản, tất định theo seed."""
    source = random.Random(seed)
    found = []

    def add(name, text, method="", **options):
        typist = Typist(**options)
        found.append(Scenario(name, typist, text, method))
        return typist

    type_raw(add("raw Telex, host input method", SENTENCES[0], "telex"), SENTENCES[0], "telex")
    type_raw(add("raw VNI, host input method, fast typing", SENTENCES[1], "vni", rollover=True), SENTENCES[1], "vni")
    type_raw(add("raw Telex from a Mac keyboard", SENTENCES[2], "telex", scan_codes=False), SENTENCES[2], "telex")

    typist = add("Windows tool, Telex, packet keys", SENTENCES[0])
    type_with_tool(typist, SENTENCES[0], "telex", typist.packets)
    typist = add("Windows tool, VNI, packet keys, stray key-ups, heartbeats", SENTENCES[2], heartbeats=True)
    type_with_tool(typist, SENTENCES[2], "vni", typist.packets, stray_key_up=True)
    typist = add("Mac tool, Telex, Unicode strings", SENTENCES[3], scan_codes=False)
    type_with_tool(typist, SENTENCES[3], "telex", typist.text)

    type_with_layout(add("Vietnamese keyboard layout, combining tones", SENTENCES[1]), SENTENCES[1])

    # Phím chết: lần nhấn phím chết không sinh gì, phím sau cho ký tự đã ghép.
    typist = add("dead keys", "Café Müller, señor")
    for part in ("Caf", "é", " M", "ü", "ller, se", "ñ", "or"):
        (typist.chars if part.isascii() else typist.text)(part)

    phrase = "Chúc mừng sinh nhật \U0001f382 Đà Lạt!"
    add("input method commits a phrase", phrase).text(phrase)
    typist = add("emoji as packet keys", "Vui quá \U0001f389")
    typist.packets("Vui quá \U0001f389")

    # Giữ Shift suốt cả từ: chữ tới khi Shift còn giữ không được thành phím tắt, và Shift vẫn đúng sau đó.
    typist = add("Shift held while the tool retypes", "HUẾ xưa")
    typist.shift(True)
    type_with_tool(typist, "HUẾ", "telex", typist.text)
    typist.shift(False)
    type_with_tool(typist, " xưa", "telex", typist.packets)

    typist = add("Caps Lock, host input method", "ĐÀ NẴNG đêm nay", "telex")
    typist.tap(CAPS_LOCK)
    type_raw(typist, "đà nẵng ", "telex")
    typist.tap(CAPS_LOCK)
    type_raw(typist, "đêm nay", "telex")

    # Cửa sổ phiên mất focus khi Shift và một chữ đang giữ: host phải nhả cả hai, không thì phần sau thành chữ hoa.
    typist = add("window loses focus with keys held", "Xin chào", "telex")
    typist.shift(True)
    typist.key(US_KEYS["x"][0], True)
    typist.event("release")
    typist.shift_held = False
    type_raw(typist, "in chào", "telex")

    # Host Windows bản cũ không nhận chữ: mỗi ký tự thành phím packet.
    typist = add("text to an older Windows host", "Đường về nhà \U0001f3e1")
    typist.event("peer_old_windows")
    typist.text("Đường về ")
    typist.text("nhà \U0001f3e1")
    typist.event("peer_new")

    # Host Mac bản cũ không gõ được cả hai: không gửi gì, phím thường và chữ sau khi host lên bản mới vẫn đúng.
    typist = add("text to an older Mac host", "Da Lat Đà Lạt")
    typist.event("peer_old_mac")
    typist.text("Đà ")
    typist.packets("Lạt")
    typist.chars("Da Lat ")
    typist.event("peer_new")
    typist.text("Đà ")
    typist.packets("Lạt")

    words = " ".join(random_syllable(source) for _ in range(24))
    method = source.choice(METHODS)
    typist = add(f"random words, {method}", words, scan_codes=source.random() < 0.5, heartbeats=source.random() < 0.5)
    for index, word in enumerate(words.split(" ")):
        send = source.choice((typist.packets, typist.text))
        type_with_tool(typist, (" " if index else "") + word, method, send, stray_key_up=source.random() < 0.5)
    return found


def trace_steps(items):
    """Các bước của mọi kịch bản; trước mỗi kịch bản và ở cuối có một phím mốc mang số thứ tự."""
    steps = []
    for index, scenario in enumerate(items):
        steps += [("key", MARKER, down, index + 1) for down in (True, False)]
        steps += scenario.steps
    return steps + [("key", MARKER, down, len(items) + 1) for down in (True, False)]


def step_line(step):
    if step[0] == "key":
        return f"key {step[1]} {int(step[2])} {step[3]} 0"
    if step[0] == "text":
        return "text " + step[1].encode("utf-8").hex()
    return step[0]


def trace_text(items):
    return "".join(step_line(step) + "\n" for step in trace_steps(items))


# ---- Chấm nhật ký ----

def expected_log(steps, windows, mac=False):
    """Sự kiện host phải tiêm cho các bước này; hai app chạy cùng một máy nên cùng hệ điều hành.

    Windows phát lại phím packet bằng SendInput nên nhận nguyên phím; hệ khác gõ ký tự đó như chữ, đúng một lần.
    Windows nhả phím bổ trợ đang giữ trước khi gõ chữ rồi nhấn lại, để chữ không thành phím tắt.
    Phím không kèm mã quét: Windows điền theo bàn phím US, hệ khác gửi 0 và host suy từ mã phím.
    A Mac host releases only keys it pressed itself (ApplyRemoteKey tracks local_keys per controller since upstream
    v1.7.11), so the stray release an input tool lets through never reaches its keyboard.
    """
    events, held, old_peer, units = [], {}, "", []

    def packet(unit):
        if windows:
            events.extend([("key", PACKET, True, unit), ("key", PACKET, False, unit)])
            return
        units.append(unit)
        if not 0xD800 <= unit <= 0xDBFF:
            text = b"".join(item.to_bytes(2, "little") for item in units).decode("utf-16-le")
            units.clear()
            events.append(("text", text))

    for step in steps:
        if old_peer == "peer_old_mac" and (step[0] == "text" or step[:2] == ("key", PACKET)):
            continue
        if step[0] == "key" and step[1] == PACKET:
            if step[2]:
                packet(step[3])
        elif step[0] == "key":
            _, vk, down, scan = step
            if not scan and windows:
                scan = SCAN_CODES[vk]
            if mac and not down and vk not in held:
                continue
            events.append(("key", vk, down, scan))
            held.pop(vk, None)
            if down:
                held[vk] = scan
        elif step[0] == "text" and old_peer:
            for unit in utf16_units(step[1]):
                packet(unit)
        elif step[0] == "text":
            modifiers = [(vk, scan) for vk, scan in held.items() if vk in MODIFIERS] if windows else []
            events += [("key", vk, False, scan) for vk, scan in modifiers]
            events.append(step)
            events += [("key", vk, True, scan) for vk, scan in modifiers]
        elif step[0] == "release":
            events += [("key", vk, False, scan) for vk, scan in held.items()]
            held.clear()
        elif step[0].startswith("peer_old"):
            old_peer = step[0]
        elif step[0] == "peer_new":
            old_peer = ""
    return events


def canonical(events):
    """Các lần nhả liền nhau không có thứ tự cố định (app giữ phím trong bảng băm): xếp lại để so được."""
    out, releases = [], []
    for event in events:
        if event[0] == "key" and not event[2]:
            releases.append(event)
            continue
        out += sorted(releases)
        releases = []
        out.append(event)
    return out + sorted(releases)


def parse_log(text):
    events = []
    for line in text.splitlines():
        words = line.split(" ")
        if words[0] == "key" and len(words) == 5:
            # Cờ extended phải bằng 0 cho mọi phím trong vết; phím mũi tên của vòng input đứng sau mốc cuối.
            events.append(("key", int(words[1]), words[2] == "1", int(words[3])) + (("extended",) if words[4] != "0" else ()))
        elif words[0] == "text" and len(words) == 2:
            events.append(("text", bytes.fromhex(words[1]).decode("utf-8")))
        else:
            raise ValueError("unreadable line in the typing log")
    return events


class Editor:
    """Ô soạn thảo nhận đúng các sự kiện host sẽ tiêm, có hoặc không có bộ gõ ghép chữ ở host."""

    def __init__(self, method="", windows=False):
        self.method = method
        self.windows = windows
        self.done = ""
        self.word = ""
        self.held = set()
        self.caps = False
        self.units = []

    def text(self):
        return unicodedata.normalize("NFC", self.done + (compose(self.word, self.method) if self.word else ""))

    def commit(self):
        self.done, self.word = self.text(), ""

    def insert(self, text):
        self.commit()
        self.done += text

    def character(self, char):
        if char.isalpha() and bool(self.held & {0x10, 0xA0, 0xA1}) != self.caps:
            char = char.upper()
        if self.method and (char.isalpha() or (self.word and char.isdigit())):
            self.word += char
        else:
            self.insert(char)

    def apply(self, event):
        if event[0] == "text":
            self.insert(event[1])
            return
        vk, down, scan = event[1:4]
        if not down:
            self.held.discard(vk)
            return
        self.held.add(vk)
        if vk == PACKET:
            # Chỉ Windows hiểu phím packet; trên hệ khác nó không gõ ra gì.
            if not self.windows:
                return
            self.units.append(scan)
            if not 0xD800 <= scan <= 0xDBFF:
                self.insert(b"".join(unit.to_bytes(2, "little") for unit in self.units).decode("utf-16-le"))
                self.units = []
        elif vk == CAPS_LOCK:
            self.caps = not self.caps
        elif vk == BACKSPACE:
            self.commit()
            self.done = self.done[:-1]
        elif vk in US_CHARACTERS and not self.held & (MODIFIERS - {0x10, 0xA0, 0xA1}):
            self.character(US_CHARACTERS[vk])


def split_log(events, count):
    """Cắt nhật ký theo phím mốc thành count phần; None khi thiếu mốc hay sai thứ tự."""
    starts = [index for index, event in enumerate(events) if event[0] == "key" and event[1] == MARKER and event[2]]
    if [events[index][3] for index in starts] != list(range(1, count + 2)):
        return None
    return [events[start + 2:end] for start, end in zip(starts, starts[1:])]


def check_log(items, text, windows, mac=False):
    """Danh sách vấn đề của một nhật ký host so với vết đã phát."""
    try:
        events = parse_log(text)
    except ValueError as error:
        return [f"typing: {error}"]
    parts = split_log(events, len(items))
    if parts is None:
        return ["typing: the host log does not hold every scenario in order"]
    problems = []
    for scenario, part in zip(items, parts):
        editor = Editor(scenario.method, windows)
        for event in part:
            editor.apply(event)
        wanted = unicodedata.normalize("NFC", scenario.text)
        if editor.text() != wanted:
            problems.append(f"typing ({scenario.name}): expected {wanted!r}, the host would type {editor.text()!r}")
        if editor.held:
            problems.append(f"typing ({scenario.name}): keys left held on the host: {sorted(editor.held)}")
        actual, expected = canonical(part), canonical(expected_log(scenario.steps, windows, mac))
        if actual != expected:
            index = next((i for i, pair in enumerate(zip(actual, expected)) if pair[0] != pair[1]),
                         min(len(actual), len(expected)))
            problems.append(f"typing ({scenario.name}): event {index} of {len(expected)} differs: expected "
                            f"{expected[index:index + 2]}, got {actual[index:index + 2]}")
    return problems


def new_seed():
    """Seed của lượt này; đặt CROSSDESK_TYPING_SEED để chạy lại đúng một lượt hỏng."""
    value = os.environ.get(SEED_VARIABLE, "")
    return int(value) if value.isdigit() else secrets.randbelow(1 << 32)
