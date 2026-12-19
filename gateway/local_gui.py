"""Desktop Local GUI (T10) for SmartHome 3 Zones IoT Gateway."""

import argparse
import queue
import threading
import tkinter as tk
from tkinter import scrolledtext, ttk
from typing import Any, Dict

from config import SERIAL_PORT
from llm_assistant import LLMAssistant
from main_gateway import IoTGateway


class SmartHomeGUI:
    """Tkinter desktop dashboard for monitoring, direct control, AI alerts, and LLM chat."""

    def __init__(self, root: tk.Tk, port: str, mock: bool) -> None:
        self.root = root
        self.root.title("SmartHome 3 Zones - IoT Gateway & AI Assistant")
        self.root.geometry("980x700")
        self.root.configure(bg="#0f172a")

        self.ui_queue: queue.Queue = queue.Queue()
        self.llm = LLMAssistant()
        self.gateway = IoTGateway(
            port=port,
            mock=mock,
            on_telemetry=lambda pkt: self.ui_queue.put(("telemetry", pkt)),
            on_log=lambda line: self.ui_queue.put(("log", line)),
        )

        self._build_ui()
        self.gateway.start(blocking=False)
        self.root.after(100, self._poll_queue)
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)

    def _build_ui(self) -> None:
        style = ttk.Style()
        style.theme_use("clam")

        # Top Status Bar
        top = tk.Frame(self.root, bg="#1e293b", padx=12, pady=10)
        top.pack(fill="x", padx=10, pady=(10, 6))

        self.lbl_mode = tk.Label(top, text="MODE: --", fg="#38bdf8", bg="#1e293b", font=("Segoe UI", 12, "bold"))
        self.lbl_mode.pack(side="left", padx=(0, 16))

        self.lbl_alarm = tk.Label(top, text="ALARM: 0", fg="#4ade80", bg="#1e293b", font=("Segoe UI", 11, "bold"))
        self.lbl_alarm.pack(side="left", padx=(0, 16))

        self.lbl_ai = tk.Label(top, text="AI: Normal (0.00)", fg="#4ade80", bg="#1e293b", font=("Segoe UI", 11, "bold"))
        self.lbl_ai.pack(side="left", padx=(0, 16))

        self.lbl_mqtt = tk.Label(top, text="MQTT: --", fg="#cbd5e1", bg="#1e293b", font=("Segoe UI", 10))
        self.lbl_mqtt.pack(side="left")

        btn_box = tk.Frame(top, bg="#1e293b")
        btn_box.pack(side="right")
        tk.Button(btn_box, text="NORMAL", bg="#16a34a", fg="white", relief="flat", padx=10,
                  command=lambda: self.gateway.send_command({"cmd": "SET_MODE", "val": "NORMAL"})).pack(side="left", padx=3)
        tk.Button(btn_box, text="SECURITY", bg="#dc2626", fg="white", relief="flat", padx=10,
                  command=lambda: self.gateway.send_command({"cmd": "SET_MODE", "val": "SECURITY"})).pack(side="left", padx=3)
        tk.Button(btn_box, text="AUTO RESET", bg="#475569", fg="white", relief="flat", padx=10,
                  command=lambda: self.gateway.send_command({"cmd": "AUTO_RESET"})).pack(side="left", padx=3)

        # 3 Zones Grid
        zones = tk.Frame(self.root, bg="#0f172a")
        zones.pack(fill="x", padx=10, pady=4)
        for i in range(3):
            zones.columnconfigure(i, weight=1)

        # Zone 1: Gate
        z1 = self._make_card(zones, "Khu 1: Cổng & An ninh", 0)
        self.lbl_gate = self._make_row(z1, "Trạng thái cổng: --")
        self.lbl_dist = self._make_row(z1, "Khoảng cách: -- cm")
        z1_btns = tk.Frame(z1, bg="#1e293b")
        z1_btns.pack(fill="x", pady=(8, 0))
        tk.Button(z1_btns, text="Mở cổng", bg="#0284c7", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "GATE", "val": "OPEN"})).pack(side="left", padx=3)
        tk.Button(z1_btns, text="Đóng cổng", bg="#475569", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "GATE", "val": "CLOSE"})).pack(side="left", padx=3)

        # Zone 2: Living Room
        z2 = self._make_card(zones, "Khu 2: Phòng khách", 1)
        self.lbl_pir = self._make_row(z2, "Chuyển động PIR: --")
        self.lbl_light = self._make_row(z2, "Ánh sáng ADC: --")
        self.lbl_usb = self._make_row(z2, "Đèn bàn USB: --")
        z2_btns = tk.Frame(z2, bg="#1e293b")
        z2_btns.pack(fill="x", pady=(8, 0))
        tk.Button(z2_btns, text="Bật USB", bg="#0284c7", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "USB", "val": 1})).pack(side="left", padx=3)
        tk.Button(z2_btns, text="Tắt USB", bg="#475569", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "USB", "val": 0})).pack(side="left", padx=3)
        tk.Button(z2_btns, text="Đổi màu LED", bg="#7c3aed", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "LED_COLOR"})).pack(side="left", padx=3)

        # Zone 3: Climate
        z3 = self._make_card(zones, "Khu 3: Vi khí hậu", 2)
        self.lbl_temp = self._make_row(z3, "Nhiệt độ: -- °C | Độ ẩm: -- %")
        self.lbl_fan = self._make_row(z3, "Quạt PWM: -- | Relay: --")
        z3_btns = tk.Frame(z3, bg="#1e293b")
        z3_btns.pack(fill="x", pady=(8, 0))
        tk.Button(z3_btns, text="Quạt OFF", bg="#475569", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "FAN", "val": 0})).pack(side="left", padx=2)
        tk.Button(z3_btns, text="MED", bg="#0284c7", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "FAN", "val": 150})).pack(side="left", padx=2)
        tk.Button(z3_btns, text="HIGH", bg="#0284c7", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "FAN", "val": 255})).pack(side="left", padx=2)
        tk.Button(z3_btns, text="Relay ON", bg="#ea580c", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "RELAY", "val": 1})).pack(side="left", padx=2)
        tk.Button(z3_btns, text="OFF", bg="#475569", fg="white", relief="flat",
                  command=lambda: self.gateway.send_command({"cmd": "RELAY", "val": 0})).pack(side="left", padx=2)

        # LLM Virtual Assistant Panel (N01)
        llm_frame = tk.LabelFrame(
            self.root,
            text=" Trợ lý ảo AI (Gemini LLM - N01) ",
            bg="#1e293b",
            fg="#7dd3fc",
            font=("Segoe UI", 10, "bold"),
            padx=10,
            pady=8,
        )
        llm_frame.pack(fill="both", expand=True, padx=10, pady=6)

        self.txt_chat = scrolledtext.ScrolledText(
            llm_frame, height=8, bg="#0f172a", fg="#e2e8f0", font=("Consolas", 10), state="disabled"
        )
        self.txt_chat.pack(fill="both", expand=True, pady=(0, 6))

        llm_input = tk.Frame(llm_frame, bg="#1e293b")
        llm_input.pack(fill="x")
        self.ent_prompt = tk.Entry(llm_input, bg="#0f172a", fg="#f8fafc", insertbackground="white", font=("Segoe UI", 10))
        self.ent_prompt.pack(side="left", fill="x", expand=True, padx=(0, 8), ipady=4)
        self.ent_prompt.bind("<Return>", lambda _e: self._send_llm())
        tk.Button(llm_input, text="Gửi lệnh AI", bg="#0284c7", fg="white", relief="flat", padx=14, pady=4,
                  command=self._send_llm).pack(side="right")

        mode_hint = "Gemini API sẵn sàng" if self.llm.is_llm_ready() else "Chưa có GEMINI_API_KEY -> dùng bộ phân tích tiếng Việt cục bộ"
        self._append_chat("System", mode_hint)

        # Serial / MQTT Log Panel
        log_frame = tk.LabelFrame(
            self.root,
            text=" Gateway Log (Serial / MQTT / AI) ",
            bg="#1e293b",
            fg="#94a3b8",
            font=("Segoe UI", 9, "bold"),
            padx=10,
            pady=6,
        )
        log_frame.pack(fill="both", expand=True, padx=10, pady=(0, 10))
        self.txt_log = scrolledtext.ScrolledText(
            log_frame, height=7, bg="#020617", fg="#94a3b8", font=("Consolas", 9), state="disabled"
        )
        self.txt_log.pack(fill="both", expand=True)

    @staticmethod
    def _make_card(parent: tk.Widget, title: str, col: int) -> tk.LabelFrame:
        card = tk.LabelFrame(
            parent, text=f" {title} ", bg="#1e293b", fg="#7dd3fc", font=("Segoe UI", 10, "bold"), padx=10, pady=8
        )
        card.grid(row=0, column=col, sticky="nsew", padx=4)
        return card

    @staticmethod
    def _make_row(parent: tk.Widget, text: str) -> tk.Label:
        lbl = tk.Label(parent, text=text, fg="#e2e8f0", bg="#1e293b", font=("Segoe UI", 10), anchor="w")
        lbl.pack(fill="x", pady=2)
        return lbl

    def _append_chat(self, sender: str, text: str) -> None:
        self.txt_chat.configure(state="normal")
        self.txt_chat.insert("end", f"[{sender}] {text}\n")
        self.txt_chat.see("end")
        self.txt_chat.configure(state="disabled")

    def _append_log(self, line: str) -> None:
        self.txt_log.configure(state="normal")
        self.txt_log.insert("end", line + "\n")
        self.txt_log.see("end")
        self.txt_log.configure(state="disabled")

    def _send_llm(self) -> None:
        prompt = self.ent_prompt.get().strip()
        if not prompt:
            return
        self.ent_prompt.delete(0, "end")
        self._append_chat("Bạn", prompt)

        def worker() -> None:
            res = self.llm.process_message(prompt, self.gateway.latest_telemetry)
            self.ui_queue.put(("llm_result", res))

        threading.Thread(target=worker, daemon=True).start()

    def _update_telemetry(self, d: Dict[str, Any]) -> None:
        mode = d.get("mode", "--")
        alarm = int(d.get("alarm", 0))
        ai_anom = bool(d.get("ai_anomaly", False))
        ai_score = float(d.get("ai_score", 0.0))
        ai_reason = d.get("ai_reason", "normal")

        self.lbl_mode.config(text=f"MODE: {mode}", fg="#f87171" if mode == "SECURITY" else "#38bdf8")
        self.lbl_alarm.config(text=f"ALARM: {alarm}", fg="#ef4444" if alarm > 0 else "#4ade80")
        self.lbl_ai.config(
            text=f"AI: {'CẢNH BÁO' if ai_anom else 'Normal'} ({ai_score:.2f} - {ai_reason})",
            fg="#f87171" if ai_anom else "#4ade80",
        )
        self.lbl_mqtt.config(text="MQTT: Connected" if self.gateway.mqtt_connected else "MQTT: Offline/Local")

        self.lbl_gate.config(text=f"Trạng thái cổng: {d.get('gate', '--')}")
        self.lbl_dist.config(text=f"Khoảng cách: {d.get('dist', '--')} cm")
        self.lbl_pir.config(text=f"Chuyển động PIR: {'Có người' if d.get('pir', 0) else 'Không'}")
        self.lbl_light.config(text=f"Ánh sáng ADC: {d.get('light', '--')}")
        self.lbl_usb.config(text=f"Đèn bàn USB: {'BẬT' if d.get('usb', 0) else 'TẮT'}")
        self.lbl_temp.config(text=f"Nhiệt độ: {d.get('temp', '--')} °C | Độ ẩm: {d.get('hum', '--')} %")
        fan_val = int(d.get('fan', 0))
        fan_str = "OFF (0)" if fan_val == 0 else (f"MED ({fan_val}) - LED Cam" if fan_val < 200 else f"HIGH ({fan_val}) - LED Xanh")
        self.lbl_fan.config(text=f"Quạt: {fan_str} | Relay: {'BẬT' if d.get('relay', 0) else 'TẮT'}")

    def _poll_queue(self) -> None:
        while not self.ui_queue.empty():
            kind, payload = self.ui_queue.get_nowait()
            if kind == "telemetry":
                self._update_telemetry(payload)
            elif kind == "log":
                self._append_log(payload)
            elif kind == "llm_result":
                self._append_chat(f"AI ({payload.get('source')})", payload.get("reply", ""))
                for cmd in payload.get("commands", []):
                    self.gateway.send_command(cmd)
        self.root.after(100, self._poll_queue)

    def _on_close(self) -> None:
        self.gateway.stop()
        self.root.destroy()


def main() -> None:
    parser = argparse.ArgumentParser(description="SmartHome 3 Zones Desktop GUI")
    parser.add_argument("--port", default=SERIAL_PORT, help="Serial COM port (e.g., COM5)")
    parser.add_argument("--mock", action="store_true", help="Run in mock mode without hardware")
    args = parser.parse_args()

    root = tk.Tk()
    SmartHomeGUI(root, port=args.port, mock=args.mock)
    root.mainloop()


if __name__ == "__main__":
    main()
