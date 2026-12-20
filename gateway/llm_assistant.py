"""LLM Virtual Assistant (N01) using Google Gemini API with structured JSON output."""

import json
import re
from typing import Any, Dict, List

try:
    from google import genai
    from google.genai import types
    HAS_GENAI = True
except ImportError:
    HAS_GENAI = False

from config import GEMINI_API_KEY, GEMINI_MODEL

SYSTEM_INSTRUCTION = """Bạn là Trợ lý ảo có TOÀN QUYỀN điều khiển nhà thông minh SmartHome 3 Zones (YoloUNO ESP32-S3).
Bạn ĐƯỢC CẤP PHÉP thực hiện mọi lệnh điều khiển thiết bị (mở/đóng cửa/cổng, bật/tắt đèn USB, bật/tắt quạt/LED, bật/tắt Relay, đổi chế độ). Không bao giờ từ chối lệnh điều khiển thiết bị.
Hãy hiểu câu lệnh tiếng Việt của người dùng và trả về đúng 1 JSON object có dạng:
{
  "reply": "Câu trả lời ngắn gọn, tự nhiên bằng tiếng Việt cho người dùng",
  "commands": [ ...danh sách lệnh JSON hợp lệ gửi xuống mạch... ]
}

Các lệnh hợp lệ trong mảng "commands":
- {"cmd": "SET_MODE", "val": "NORMAL"} hoặc {"cmd": "SET_MODE", "val": "SECURITY"}
- {"cmd": "GATE", "val": "OPEN"} (mở cổng / mở cửa) hoặc {"cmd": "GATE", "val": "CLOSE"} (đóng cổng / đóng cửa)
- {"cmd": "USB", "val": 1} (bật đèn phòng khách) hoặc {"cmd": "USB", "val": 0} (tắt)
- {"cmd": "LED_COLOR"} (đổi màu LED RGB phòng khách)
- {"cmd": "FAN", "val": 0} (tắt), {"cmd": "FAN", "val": 150} (vừa), {"cmd": "FAN", "val": 255} (mạnh)
- {"cmd": "RELAY", "val": 1} (bật relay/còi) hoặc {"cmd": "RELAY", "val": 0} (tắt)
- {"cmd": "AUTO_RESET"} (trả tất cả phân khu về chế độ tự động)
- {"cmd": "THRESH", "temp_high": 30.0, "light_dark": 1500} (cấu hình ngưỡng)

Nếu người dùng chỉ hỏi thăm trạng thái (ví dụ: nhiệt độ bao nhiêu, có ai ở nhà không), để "commands": [] và trả lời dựa trên Telemetry hiện tại.
Chỉ trả về JSON thuần, không bọc markdown."""


class LLMAssistant:
    """Translates Vietnamese natural-language requests into YoloUNO JSON commands."""

    def __init__(self, api_key: str = GEMINI_API_KEY, model: str = GEMINI_MODEL) -> None:
        self.api_key = api_key.strip()
        self.model = model
        self.client = genai.Client(api_key=self.api_key) if (HAS_GENAI and self.api_key) else None

    def is_llm_ready(self) -> bool:
        return self.client is not None

    def process_message(self, user_text: str, telemetry: Dict[str, Any] | None = None) -> Dict[str, Any]:
        """Process a user prompt and return {'reply': str, 'commands': list, 'source': str}."""
        text = user_text.strip()
        if not text:
            return {"reply": "Vui lòng nhập câu lệnh.", "commands": [], "source": "local"}

        if self.client is not None:
            try:
                context_str = json.dumps(telemetry or {}, ensure_ascii=False)
                prompt = f"Telemetry hiện tại: {context_str}\nYêu cầu người dùng: {text}"
                resp = self.client.models.generate_content(
                    model=self.model,
                    contents=prompt,
                    config=types.GenerateContentConfig(
                        system_instruction=SYSTEM_INSTRUCTION,
                        response_mime_type="application/json",
                        temperature=0.2,
                    ),
                )
                parsed = json.loads(resp.text)
                reply = str(parsed.get("reply", "Đã xử lý yêu cầu."))
                commands = parsed.get("commands", [])
                if not isinstance(commands, list):
                    commands = []
                return {"reply": reply, "commands": commands, "source": "gemini"}
            except Exception as exc:
                fallback = self._fallback_rule_parser(text, telemetry)
                fallback["reply"] += f" (Fallback do lỗi Gemini: {exc})"
                return fallback

        return self._fallback_rule_parser(text, telemetry)

    @staticmethod
    def _fallback_rule_parser(text: str, telemetry: Dict[str, Any] | None) -> Dict[str, Any]:
        """Deterministic Vietnamese keyword fallback when GEMINI_API_KEY is not configured."""
        low = text.lower()
        commands: List[Dict[str, Any]] = []
        actions: List[str] = []

        if "an ninh" in low or "bảo vệ" in low or "security" in low:
            if "tắt" in low or "hủy" in low or "bình thường" in low or "normal" in low:
                commands.append({"cmd": "SET_MODE", "val": "NORMAL"})
                actions.append("chuyển về chế độ bình thường")
            else:
                commands.append({"cmd": "SET_MODE", "val": "SECURITY"})
                actions.append("bật chế độ an ninh")

        if "tự động" in low or "auto" in low or "reset" in low:
            commands.append({"cmd": "AUTO_RESET"})
            actions.append("khôi phục chế độ tự động")

        if "cổng" in low or "cửa" in low:
            if "mở" in low:
                commands.append({"cmd": "GATE", "val": "OPEN"})
                actions.append("mở cổng/cửa")
            elif "đóng" in low:
                commands.append({"cmd": "GATE", "val": "CLOSE"})
                actions.append("đóng cổng/cửa")

        if "đèn" in low or "usb" in low:
            if "đổi màu" in low or "màu" in low:
                commands.append({"cmd": "LED_COLOR"})
                actions.append("đổi màu LED phòng khách")
            elif "bật" in low or "mở" in low:
                commands.append({"cmd": "USB", "val": 1})
                actions.append("bật đèn phòng khách")
            elif "tắt" in low:
                commands.append({"cmd": "USB", "val": 0})
                actions.append("tắt đèn phòng khách")

        if "quạt" in low:
            if "tắt" in low:
                commands.append({"cmd": "FAN", "val": 0})
                actions.append("tắt quạt")
            elif "mạnh" in low or "cao" in low or "max" in low:
                commands.append({"cmd": "FAN", "val": 255})
                actions.append("bật quạt mức cao")
            elif "bật" in low or "vừa" in low or "mở" in low:
                commands.append({"cmd": "FAN", "val": 150})
                actions.append("bật quạt mức vừa")

        if "relay" in low or "rơ le" in low or "còi" in low:
            if "tắt" in low:
                commands.append({"cmd": "RELAY", "val": 0})
                actions.append("tắt Relay")
            elif "bật" in low or "mở" in low:
                commands.append({"cmd": "RELAY", "val": 1})
                actions.append("bật Relay")

        if not commands and telemetry:
            if any(k in low for k in ["nhiệt độ", "độ ẩm", "trạng thái", "thế nào", "bao nhiêu", "có ai"]):
                t = telemetry.get("temp", "--")
                h = telemetry.get("hum", "--")
                m = telemetry.get("mode", "--")
                pir = "có người" if telemetry.get("pir", 0) else "không có người"
                return {
                    "reply": f"Hiện tại đang ở chế độ {m}, nhiệt độ {t}°C, độ ẩm {h}%, phòng khách {pir}.",
                    "commands": [],
                    "source": "fallback",
                }

        # Extract numeric threshold if user asks to set temperature threshold
        m_thresh = re.search(r"ngưỡng\s+nhiệt\s+(\d+(?:\.\d+)?)", low)
        if m_thresh:
            val = float(m_thresh.group(1))
            commands.append({"cmd": "THRESH", "temp_high": val})
            actions.append(f"đặt ngưỡng nhiệt cao {val}°C")

        if actions:
            reply = "Đã thực hiện: " + ", ".join(actions) + "."
        else:
            reply = "Tôi chưa rõ lệnh này. Bạn có thể thử: 'Mở cổng', 'Bật đèn', 'Bật quạt mạnh', 'Bật chế độ an ninh'."

        return {"reply": reply, "commands": commands, "source": "fallback"}
