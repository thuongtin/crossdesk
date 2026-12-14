# Trợ lý UI Automation của gui_smoke_windows.py: một tiến trình PowerShell sống suốt lượt fuzz,
# đọc lệnh từng dòng trên stdin và trả mỗi lệnh đúng một dòng JSON trên stdout.
#
#   uia <hwnd>                     phần tử con của cửa sổ: [{"id","type","name","enabled","patterns"}]
#   press <hwnd> <id>              Invoke, hoặc Toggle, SelectionItem.Select, ExpandCollapse.Expand
#   set <hwnd> <id> <base64 UTF-8> ValuePattern.SetValue
#   quit
#
# Chỉ dùng API ngữ nghĩa của UI Automation: không di chuột, không gửi phím, không kích hoạt cửa
# sổ. id của một cửa sổ chỉ có hiệu lực tới lệnh uia kế tiếp trên chính cửa sổ đó. Mọi ký tự ngoài ASCII được viết dạng \uXXXX nên
# bảng mã của console không làm hỏng nhãn tiếng Việt.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
Add-Type -ReferencedAssemblies UIAutomationClient, UIAutomationTypes -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Text;
using System.Windows.Automation;

public static class SmokeUia {
  static readonly Dictionary<long, List<AutomationElement>> caches = new Dictionary<long, List<AutomationElement>>();
  const int MaxElements = 4000;

  static string Quote(string text) {
    var builder = new StringBuilder("\"");
    foreach (char c in text ?? "") {
      if (c == '"' || c == '\\') { builder.Append('\\').Append(c); }
      else if (c < 0x20 || c > 0x7e) { builder.AppendFormat("\\u{0:x4}", (int)c); }
      else { builder.Append(c); }
    }
    return builder.Append('"').ToString();
  }

  public static string Error(string message) {
    return "{\"ok\":false,\"error\":" + Quote(message) + "}";
  }

  static string PatternNames(AutomationElement element) {
    var names = new List<string>();
    foreach (AutomationPattern pattern in element.GetSupportedPatterns()) {
      names.Add(pattern.ProgrammaticName.Replace("PatternIdentifiers.Pattern", ""));
    }
    return string.Join(",", names.ToArray());
  }

  public static string Elements(long handle) {
    var cache = new List<AutomationElement>();
    caches[handle] = cache;
    var root = AutomationElement.FromHandle(new IntPtr(handle));
    var all = root.FindAll(TreeScope.Descendants, Condition.TrueCondition);
    var builder = new StringBuilder("{\"ok\":true,\"elements\":[");
    int count = 0;
    foreach (AutomationElement element in all) {
      if (count >= MaxElements) break;
      var current = element.Current;
      if (count > 0) builder.Append(',');
      builder.AppendFormat("{{\"id\":{0},\"type\":{1},\"name\":{2},\"enabled\":{3},\"offscreen\":{4},\"patterns\":{5}}}",
          cache.Count, Quote(current.ControlType.ProgrammaticName.Replace("ControlType.", "")),
          Quote(current.Name), current.IsEnabled ? "true" : "false", current.IsOffscreen ? "true" : "false",
          Quote(PatternNames(element)));
      cache.Add(element);
      count++;
    }
    return builder.Append("]}").ToString();
  }

  static AutomationElement Cached(long handle, int id) {
    List<AutomationElement> cache;
    if (!caches.TryGetValue(handle, out cache) || id < 0 || id >= cache.Count) {
      throw new ArgumentException("unknown element " + handle + " " + id);
    }
    return cache[id];
  }

  public static string Press(long handle, int id) {
    var element = Cached(handle, id);
    object pattern;
    if (element.TryGetCurrentPattern(InvokePattern.Pattern, out pattern)) {
      ((InvokePattern)pattern).Invoke();
      return "{\"ok\":true,\"via\":\"Invoke\"}";
    }
    if (element.TryGetCurrentPattern(TogglePattern.Pattern, out pattern)) {
      ((TogglePattern)pattern).Toggle();
      return "{\"ok\":true,\"via\":\"Toggle\"}";
    }
    if (element.TryGetCurrentPattern(SelectionItemPattern.Pattern, out pattern)) {
      ((SelectionItemPattern)pattern).Select();
      return "{\"ok\":true,\"via\":\"SelectionItem\"}";
    }
    if (element.TryGetCurrentPattern(ExpandCollapsePattern.Pattern, out pattern)) {
      ((ExpandCollapsePattern)pattern).Expand();
      return "{\"ok\":true,\"via\":\"ExpandCollapse\"}";
    }
    return Error("the element supports no press pattern (" + PatternNames(element) + ")");
  }

  public static string SetText(long handle, int id, string base64) {
    var element = Cached(handle, id);
    object pattern;
    if (!element.TryGetCurrentPattern(ValuePattern.Pattern, out pattern)) {
      return Error("the element has no Value pattern");
    }
    ((ValuePattern)pattern).SetValue(Encoding.UTF8.GetString(Convert.FromBase64String(base64)));
    return "{\"ok\":true}";
  }

  public static string Handle(string line) {
    var parts = line.Trim().Split(' ');
    try {
      switch (parts[0]) {
        case "uia": return Elements(long.Parse(parts[1]));
        case "press": return Press(long.Parse(parts[1]), int.Parse(parts[2]));
        case "set": return SetText(long.Parse(parts[1]), int.Parse(parts[2]), parts.Length > 3 ? parts[3] : "");
        default: return Error("unknown command " + parts[0]);
      }
    } catch (Exception error) {
      return Error(error.GetType().Name + ": " + error.Message);
    }
  }
}
'@
[Console]::Out.WriteLine('{"ok":true,"ready":true}')
[Console]::Out.Flush()
while ($true) {
  $line = [Console]::In.ReadLine()
  if ($null -eq $line -or $line.Trim() -eq 'quit') { break }
  [Console]::Out.WriteLine([SmokeUia]::Handle($line))
  [Console]::Out.Flush()
}
