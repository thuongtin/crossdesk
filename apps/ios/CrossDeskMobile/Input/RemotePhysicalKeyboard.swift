import UIKit

extension UIKeyboardHIDUsage {
    var isDeleteKey: Bool { self == .keyboardDeleteOrBackspace || self == .keyboardDeleteForward }
}

/// Both keyboards send the first delete immediately and repeat only while held.
final class RemoteDeleteRepeat {
    let code: UInt
    private let task: Task<Void, Never>

    init(code: UInt, action: @escaping @MainActor () -> Void) {
        self.code = code
        task = Task { @MainActor in
            try? await Task.sleep(nanoseconds: 400_000_000)
            while !Task.isCancelled {
                action()
                try? await Task.sleep(nanoseconds: 60_000_000)
            }
        }
    }

    func cancel() { task.cancel() }
    deinit { task.cancel() }
}

/// UIKit identifies physical keys by USB HID usage. Remote desktops expect Windows virtual keys.
@MainActor
final class RemotePhysicalKeyboard {
    var send: ((UInt, Bool) -> Void)?
    var swapCtrlAndCommand = false
    private var held: [UIKeyboardHIDUsage: UInt] = [:]
    private var deleteRepeat: RemoteDeleteRepeat?

    var shortcutHeld: Bool { held.values.contains { [0x11, 0x12, 0x5B].contains($0) } }

    // Both the video surface and the system keyboard's text field can own focus.
    // Route a release to the original owner even if the host changed input methods.
    func unhandledPresses(_ presses: Set<UIPress>, down: Bool,
                          allowNewPress: (UIKey) -> Bool = { _ in true }) -> Set<UIPress> {
        var remaining = presses
        // UIKit can deliver a chord in one set. Send modifiers first on press and last on release.
        for modifier in [down, !down] {
            for press in presses {
                guard let key = press.key,
                      (0xE0...0xE7).contains(key.keyCode.rawValue) == modifier,
                      held[key.keyCode] != nil || (down && allowNewPress(key)) else { continue }
                if update(key.keyCode, down: down) { remaining.remove(press) }
            }
        }
        // Typing can resume through the local IME without calling update.
        if down && !remaining.isEmpty { deleteRepeat = nil }
        return remaining
    }

    @discardableResult
    func update(_ usage: UIKeyboardHIDUsage, down: Bool) -> Bool {
        guard let code = held[usage] ?? windowsCode(usage) else { return false }
        if down {
            // UIKit may deliver only the initial press. Use one repeat source
            // for plain delete keys and stop as soon as another key is pressed.
            if deleteRepeat?.code == code { return true }
            deleteRepeat = nil
            let previouslyHeld = held.values.contains(code)
            let repeatPress = held.updateValue(code, forKey: usage) != nil
            if !repeatPress, held.count == 1, usage.isDeleteKey, !mapped(usage) {
                deleteRepeat = RemoteDeleteRepeat(code: code) { [weak self] in
                    self?.send?(code, true)
                }
            }
            if !previouslyHeld || repeatPress { send?(code, true) }
        } else if held.removeValue(forKey: usage) != nil && !held.values.contains(code) {
            if deleteRepeat?.code == code { deleteRepeat = nil }
            send?(code, false)
        }
        return true
    }

    func releaseAll() {
        deleteRepeat = nil
        for code in Set(held.values) { send?(code, false) }
        held.removeAll()
    }

    // Keep both modifiers on the same mapping until the last one is released,
    // even if the preference or host platform changes during a shortcut.
    private var swapForCurrentChord: Bool {
        if let control = held[.keyboardLeftControl] ?? held[.keyboardRightControl] {
            return control == 0x5B
        }
        if let command = held[.keyboardLeftGUI] ?? held[.keyboardRightGUI] {
            return command == 0x11
        }
        return swapCtrlAndCommand
    }

    var mappedTypingKeys = Set<Int>()
    var mappedShortcuts = Set<Int>()

    func mapped(_ usage: UIKeyboardHIDUsage) -> Bool {
        guard !mappedTypingKeys.isEmpty, let code = windowsCode(usage) else { return false }
        if held.values.contains(where: { mappedShortcuts.contains(Int($0)) }) { return true }
        var mask = 0
        for (bit, key) in [17, 16, 18, 91].enumerated() {
            if held.values.contains(UInt(key)) { mask |= 1 << bit }
        }
        return mappedTypingKeys.contains(Int(code)) || mappedTypingKeys.contains(Int(code) | (mask << 16))
    }

    func windowsCode(_ usage: UIKeyboardHIDUsage) -> UInt? {
        let raw = UInt(usage.rawValue)
        switch raw {
        case 0x04...0x1D: return 0x41 + raw - 0x04 // A–Z
        case 0x1E...0x26: return 0x31 + raw - 0x1E // 1–9
        case 0x3A...0x45: return 0x70 + raw - 0x3A // F1–F12
        case 0x68...0x73: return 0x7C + raw - 0x68 // F13–F24
        case 0x59...0x61: return 0x61 + raw - 0x59 // Keypad 1–9
        default: break
        }
        switch usage {
        case .keyboard0: return 0x30
        case .keypad0: return 0x60
        case .keyboardReturnOrEnter, .keypadEnter: return 0x0D
        case .keyboardEscape: return 0x1B
        case .keyboardDeleteOrBackspace: return 0x08
        case .keyboardTab: return 0x09
        case .keyboardSpacebar: return 0x20
        case .keyboardHyphen: return 0xBD
        case .keyboardEqualSign, .keypadEqualSign: return 0xBB
        case .keyboardOpenBracket: return 0xDB
        case .keyboardCloseBracket: return 0xDD
        case .keyboardBackslash, .keyboardNonUSPound: return 0xDC
        case .keyboardNonUSBackslash: return 0xE2
        case .keyboardSemicolon: return 0xBA
        case .keyboardQuote: return 0xDE
        case .keyboardGraveAccentAndTilde: return 0xC0
        case .keyboardComma: return 0xBC
        case .keyboardPeriod: return 0xBE
        case .keyboardSlash: return 0xBF
        case .keyboardCapsLock: return 0x14
        case .keyboardPrintScreen: return 0x2C
        case .keyboardScrollLock: return 0x91
        case .keyboardPause: return 0x13
        case .keyboardInsert: return 0x2D
        case .keyboardHome: return 0x24
        case .keyboardPageUp: return 0x21
        case .keyboardDeleteForward: return 0x2E
        case .keyboardEnd: return 0x23
        case .keyboardPageDown: return 0x22
        case .keyboardRightArrow: return 0x27
        case .keyboardLeftArrow: return 0x25
        case .keyboardDownArrow: return 0x28
        case .keyboardUpArrow: return 0x26
        case .keypadNumLock: return 0x90
        case .keypadSlash: return 0x6F
        case .keypadAsterisk: return 0x6A
        case .keypadHyphen: return 0x6D
        case .keypadPlus: return 0x6B
        case .keypadPeriod: return 0x6E
        case .keyboardApplication: return 0x5D
        case .keyboardLeftControl, .keyboardRightControl: return swapForCurrentChord ? 0x5B : 0x11
        case .keyboardLeftShift, .keyboardRightShift: return 0x10
        case .keyboardLeftAlt, .keyboardRightAlt: return 0x12
        case .keyboardLeftGUI, .keyboardRightGUI: return swapForCurrentChord ? 0x11 : 0x5B
        default: return nil
        }
    }

    /// Fork: ký tự mà bố cục US gõ ra ở vị trí phím này, không Shift và có Shift; nil với phím không gõ ra ký tự.
    static func usCharacters(_ usage: Int) -> (String, String)? {
        switch usage {
        case 0x04...0x1D:
            let letter = String(UnicodeScalar(UInt8(0x61 + usage - 0x04)))
            return (letter, letter.uppercased())
        case 0x1E...0x27:
            let index = usage - 0x1E
            return (String(Array("1234567890")[index]), String(Array("!@#$%^&*()")[index]))
        case 0x2C: return (" ", " ")
        case 0x2D: return ("-", "_")
        case 0x2E: return ("=", "+")
        case 0x2F: return ("[", "{")
        case 0x30: return ("]", "}")
        case 0x31, 0x32, 0x64: return ("\\", "|")
        case 0x33: return (";", ":")
        case 0x34: return ("'", "\"")
        case 0x35: return ("`", "~")
        case 0x36: return (",", "<")
        case 0x37: return (".", ">")
        case 0x38: return ("/", "?")
        default: return nil
        }
    }

    /// Fork (PR 61, Devin): phím vật lý tới host Windows được gõ theo bố cục của host, mà host thường dùng bố cục
    /// US. Chỉ chuyển phím gõ ký tự khi bố cục US gõ ra đúng ký tự mà bố cục của bàn phím này vừa gõ; phím khác
    /// (`ö` của bàn phím Đức, phím chết) để UIKit ghép rồi gửi thành chữ. Phím tắt và phím không gõ ký tự vẫn đi
    /// thẳng.
    static func reproducesLocalCharacter(usage: Int, characters: String, modifiers: UIKeyModifierFlags) -> Bool {
        guard modifiers.isDisjoint(with: [.control, .alternate, .command]),
              let (plain, shifted) = usCharacters(usage) else { return true }
        // Caps Lock chỉ đổi hoa thường của chữ cái.
        if (0x04...0x1D).contains(usage) { return characters.lowercased() == plain }
        return characters == (modifiers.contains(.shift) ? shifted : plain)
    }

    /// Fork (PR 61, Devin): phím mà bố cục US gõ ra ký tự khác chỉ để UIKit gửi thành chữ khi host nhận chữ đã ghép
    /// (`supportsTextInput`, mọi host Windows và macOS hiện nay): chữ đó tới host nguyên văn, bất kể bố cục của host.
    /// Host chỉ nhận phím (bản cũ) thì phím vẫn đi thẳng như upstream để host gõ theo bố cục của nó, vì máy điều khiển
    /// không biết bố cục đó. Không gửi chữ qua đường ASCII của cầu nối (`sendText`, `MapASCII`): đường đó bỏ chữ ngoài
    /// ASCII (`é` mất), gõ lại bằng phím của bố cục US nên host AZERTY gõ `7` thay cho `&`, và tự nhấn rồi nhả Shift
    /// nên Shift người dùng đang giữ bị nhả trên host.
    static func sendsAsText(usage: Int, characters: String, modifiers: UIKeyModifierFlags,
                            hostAcceptsText: Bool) -> Bool {
        hostAcceptsText && !reproducesLocalCharacter(usage: usage, characters: characters, modifiers: modifiers)
    }
}
