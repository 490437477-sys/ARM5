# ARM5 — 5-DOF Desktop Robotic Arm

ESP32 + 5 × MG995 desktop robotic arm. Fully assembled and calibrated, controlled over USB serial or through its own Wi-Fi web page.

Buyer delivery packages in three languages, each folder is self-contained (firmware, host software, documents):

| Folder | Language | Start here |
| --- | --- | --- |
| `ARM5_English` | English | `00_Read_first.txt` |
| `ARM5_Русский` | Русский | `00_Читать_первым.txt` |
| `ARM5_中文` | 中文 | `00_先看这里.txt` |

---

## ARM5 — настольный робот-манипулятор, 5 степеней свободы

ESP32 + 5 сервоприводов MG995. Поставляется собранным и откалиброванным, управление по USB-последовательному порту или через собственную Wi-Fi точку доступа.

Комплекты для покупателя на трёх языках, каждая папка самодостаточна (прошивка, программа управления, документы):

| Папка | Язык | Начало работы |
| --- | --- | --- |
| `ARM5_English` | English | `00_Read_first.txt` |
| `ARM5_Русский` | Русский | `00_Читать_первым.txt` |
| `ARM5_中文` | 中文 | `00_先看这里.txt` |

---

## Structure / Структура

```
ARM5_<lang>/
├── 00_Read_first.txt / 00_Читать_первым.txt / 00_先看这里.txt
├── 01_Firmware/servo_control_serial_esp32/   # Arduino sketch + embedded web page
├── 02_Software/                              # desktop host (Tkinter) + Web Serial page
└── 03_Docs/                                  # user guide, flashing & wiring
```

## Key specifications / Основные параметры

| Parameter | Value |
| --- | --- |
| Controller | ESP32-DevKitC-32E (WROOM-32E, 4 MB flash, CH340C) |
| Servos | MG995 × 5 (base / shoulder / elbow / wrist / gripper) |
| Range | S0–S3 0–180°, S4 gripper 0–90° |
| Serial | 9600 8N1 / Wi-Fi AP `ESP32-Arm` → http://192.168.4.1 |
| Power | 9 V 2 A adapter (servos must not be powered from USB) |
| Reach / payload | 35 cm / 200 g |

## License / Лицензия

Documentation and example code are provided for use with the purchased product. Contact the seller before redistributing.