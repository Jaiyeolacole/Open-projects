"""Desktop remote for the ESP32 home controller. Needs PyQt5 and requests."""
import sys
import requests
from PyQt5.QtCore import Qt, QThread, pyqtSignal
from PyQt5.QtGui import QFont
from PyQt5.QtWidgets import QApplication, QLabel, QPushButton, QVBoxLayout, QWidget

BASE = "http://192.168.4.1"
KEY = "change-this-key"          # must match config.h
LOADS = {"light": "Light", "fan": "Fan", "outlet": "Wall outlet"}


class Call(QThread):
    """One request, off the interface thread so the window never freezes."""
    done = pyqtSignal(dict)
    failed = pyqtSignal(str)

    def __init__(self, name=None, on=False):
        super().__init__()
        self.name, self.on = name, on

    def run(self):
        try:
            if self.name is None:
                r = requests.get(f"{BASE}/state", timeout=3)
            else:
                r = requests.post(f"{BASE}/set", params={"name": self.name, "on": int(self.on)},
                                  headers={"X-Key": KEY}, timeout=3)
            r.raise_for_status()
            self.done.emit(r.json())
        except (requests.RequestException, ValueError) as e:
            self.failed.emit(type(e).__name__)


class Remote(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("Zyothronics")
        self.resize(360, 420)
        self.state, self.call = {}, None
        box = QVBoxLayout(self)
        self.note = QLabel("Connecting")
        self.note.setAlignment(Qt.AlignCenter)
        self.buttons = {}
        for name, label in LOADS.items():
            b = QPushButton(label)
            b.setFont(QFont("Arial", 16))
            b.setMinimumHeight(70)
            b.clicked.connect(lambda _, n=name: self.send(n))
            box.addWidget(b)
            self.buttons[name] = b
        box.addWidget(self.note)
        self.start(Call())

    def start(self, call):
        for b in self.buttons.values():
            b.setEnabled(False)
        self.call = call
        call.done.connect(self.show_state)
        call.failed.connect(self.show_error)
        call.start()

    def send(self, name):
        if not self.state:
            self.start(Call())           # not connected yet, so ask for the state first
        else:
            self.start(Call(name, not self.state.get(name, False)))

    def show_state(self, state):
        """Buttons show what the controller reports, never a guess."""
        self.state = state
        for name, b in self.buttons.items():
            on = state.get(name, False)
            b.setText(f"{LOADS[name]}: {'on' if on else 'off'}")
            b.setStyleSheet(f"background:{'#c2410c' if on else '#33691e'};color:white;border-radius:10px")
            b.setEnabled(True)
        self.note.setText("Connected")

    def show_error(self, why):
        for b in self.buttons.values():
            b.setEnabled(True)
        self.note.setText(f"No reply from the controller ({why})")


if __name__ == "__main__":
    app = QApplication(sys.argv)
    w = Remote()
    w.show()
    sys.exit(app.exec_())
