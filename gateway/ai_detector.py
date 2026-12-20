"""AI Anomaly Detector (T09) for SmartHome 3 Zones."""

from collections import deque
from typing import Any, Deque, Dict, List

import numpy as np

try:
    from sklearn.ensemble import IsolationForest
    HAS_SKLEARN = True
except ImportError:
    HAS_SKLEARN = False

from config import AI_CONTAMINATION, AI_MIN_SAMPLES_FOR_IF, AI_WINDOW_SIZE, AI_ZSCORE_THRESH


class AnomalyDetector:
    """Detects overheating, sudden spikes, and intrusion anomalies on telemetry streams."""

    def __init__(self, window_size: int = AI_WINDOW_SIZE) -> None:
        self.history: Deque[List[float]] = deque(maxlen=window_size)
        self.prev_temp: float | None = None

    @staticmethod
    def _extract_features(data: Dict[str, Any]) -> List[float]:
        return [
            float(data.get("temp", 27.0)),
            float(data.get("hum", 60.0)),
            float(data.get("dist", 400.0)),
            float(data.get("pir", 0)),
            float(data.get("light", 2000)),
        ]

    def analyze(self, data: Dict[str, Any]) -> Dict[str, Any]:
        """Analyze one telemetry sample and return anomaly status, score, and reason."""
        features = self._extract_features(data)
        temp, _hum, dist, pir, _light = features
        mode = str(data.get("mode", "NORMAL")).upper()
        alarm = int(data.get("alarm", 0))

        reasons: List[str] = []

        # 1. Domain-specific critical checks
        if alarm > 0:
            reasons.append(f"security_alarm_lvl_{alarm}")
        if mode == "SECURITY" and (pir == 1 or dist < 20.0):
            reasons.append("security_breach_pattern")
        if temp >= 34.0:
            reasons.append(f"overheat_temp_{temp:.1f}C")
        if self.prev_temp is not None and abs(temp - self.prev_temp) >= 3.0:
            reasons.append(f"sudden_temp_jump_{temp - self.prev_temp:+.1f}C")

        self.prev_temp = temp

        # 2. Statistical / ML anomaly check on sliding window
        ai_score = 0.0
        ml_anomaly = False

        if len(self.history) >= AI_MIN_SAMPLES_FOR_IF:
            arr = np.array(self.history, dtype=float)
            sample = np.array([features], dtype=float)

            if HAS_SKLEARN:
                model = IsolationForest(
                    contamination=AI_CONTAMINATION,
                    random_state=42,
                    n_estimators=50,
                )
                model.fit(arr)
                pred = int(model.predict(sample)[0])
                # decision_function < 0 means outlier; convert to positive risk score
                raw_score = float(-model.decision_function(sample)[0])
                ai_score = round(max(0.0, min(1.0, 0.5 + raw_score)), 3)
                if pred == -1 and ai_score >= 0.65:
                    ml_anomaly = True
                    reasons.append("isolation_forest_outlier")
            else:
                mean = np.mean(arr, axis=0)
                std = np.std(arr, axis=0) + 1e-6
                z_max = float(np.max(np.abs((sample[0] - mean) / std)))
                ai_score = round(min(1.0, z_max / 5.0), 3)
                if z_max >= AI_ZSCORE_THRESH:
                    ml_anomaly = True
                    reasons.append(f"zscore_outlier_{z_max:.2f}")

        # Keep history clean from extreme security/overheat events so baseline stays valid
        if not reasons:
            self.history.append(features)
        elif len(self.history) < AI_MIN_SAMPLES_FOR_IF:
            self.history.append(features)

        is_anomaly = bool(reasons) or ml_anomaly
        if is_anomaly and ai_score < 0.7:
            ai_score = 0.85 if alarm > 0 or temp >= 34.0 else 0.72

        return {
            "ai_anomaly": is_anomaly,
            "ai_score": ai_score,
            "ai_reason": ", ".join(reasons) if reasons else "normal",
        }
