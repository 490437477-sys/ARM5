/* =====================================================================================
 *  servo_control_serial_esp32.ino
 *  5 舵机机械臂控制 —— 串口 + WiFi 网页版
 *
 *  硬件：经典 ESP32（30P DevKit，排针丝印 Dxx 即 GPIOxx）+ ESP32 30P 扩展板
 *
 *  功能：
 *    1) 5 路舵机，40ms 节拍平滑插值（每步 1 度）
 *    2) 串口指令：h/help、s/status、单值统一设置、两值单舵机设置、五值批量设置
 *    3) S0~S3 限位 0~180°，S4 夹爪限位 0~90°
 *    4) 开机打印帮助；上位机发来第一个字符时自动补发一次帮助（仅一次）
 *    5) S2（小臂）内部反转：输出舵机前角度取反（180 - angle），内部仍存逻辑角度
 *    6) WiFi AP 热点 + 浏览器网页控制：滑块/按钮下发角度，与串口控制并存
 *
 *  已移除：4 路摇杆模拟量、2 路按键、死区/防抖相关逻辑。
 *
 *  舵机驱动说明：ESP32 没有 AVR 的 <Servo.h>，这里用 LEDC 硬件 PWM 直接产生
 *  50Hz 舵机脉冲，不依赖第三方库；内核 2.x / 3.x 的两套 LEDC API 均已适配。
 * ===================================================================================== */

#include <WiFi.h>
#include <WebServer.h>
#include "arm_web_page.h"

/* -------------------------- 内核版本判断（LEDC API 分支） -------------------------- */
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  #define LEDC_NEW_API 1      // 3.x：ledcAttach(pin, freq, res) / ledcWrite(pin, duty)
#else
  #define LEDC_NEW_API 0      // 2.x 及更早：ledcSetup(ch,...) + ledcAttachPin(pin,ch) / ledcWrite(ch, duty)
#endif

/* ================================ PIN MAP ================================
 *  舵机信号脚（GPIO 号，与扩展板丝印 Dxx 一一对应）。
 *  5 个舵机信号取上排 G/V/S 插座上物理连续相邻的一段：
 *  D21 — D19 — D18 — D5 — D17（从左到右 5 个相邻插座）。
 *  若改脚，只改这一块；其余代码不用动。
 *
 *  舵机编号  扩展板丝印  GPIO   说明
 *  -----------------------------------------------------------------------
 *  S0        D21        21     底座
 *  S1        D19        19     大臂
 *  S2        D18        18     小臂
 *  S3        D5         5      腕部
 *  S4        D17        17     夹爪（0~90 度）
 *
 *  已避开：GPIO0/2/12/15（启动 strapping，上电瞬间误电平会影响下载/启动）、
 *  GPIO34/35/36/39（输入专用，不能输出）、GPIO1/3（串口0 TX/RX）。
 *  本板模组为 WROOM-32E（4MB Flash、无 PSRAM），GPIO16/17 可用；
 *  若以后换成带 PSRAM 的 R2/R8 模组，GPIO16/17 会被占用，需重新选脚。
 * ======================================================================== */

const int servoPins[] = {21, 19, 18, 5, 17};
const int SERVO_COUNT = 5;

/* ===================== 舵机 PWM 参数（LEDC） ===================== */
const int SERVO_FREQ     = 50;      // 舵机标准 50Hz（周期 20ms）
const int SERVO_RES      = 16;      // 占空比分辨率 16 位（50Hz 下足够，抖动 < 1us）
const int SERVO_MIN_US   = 500;     // 0 度对应脉宽，单位 us（舵机个体差异可微调）
const int SERVO_MAX_US   = 2500;    // 180 度对应脉宽
const int PWM_PERIOD_US  = 1000000 / SERVO_FREQ;   // 20000us

/* ===================== 全局可调参数 ===================== */
const int moveDelay    = 20;        // 主循环节拍 ms（越小舵机跟随越快；20ms 节拍 => 速度较 40ms 提高一倍）
const int smoothStep   = 1;         // 平滑插值步长（度/节拍）

const int MAX_ANGLE_NORMAL = 180;
const int MAX_ANGLE_GRAB   = 90;
const int MIN_ANGLE        = 0;

const unsigned long SERIAL_BAUD = 9600;   // 与原版一致；板载串口桥走 UART0

/* ===================== WiFi AP 网页控制配置 =====================
 * 板子自己开一个热点（AP 模式），手机/电脑直连该热点后，
 * 浏览器打开网页地址即可控制，无需路由器。
 * 热点默认地址固定为 192.168.4.1。
 */
const char* AP_SSID     = "ESP32-Arm";    // 热点名称，可自行修改
const char* AP_PASSWORD = "12345678";     // 热点密码（至少 8 位；改为 "" 即开放无密码热点）
WebServer   webServer(80);

/* ===================== 舵机输出封装（替代 Servo 库） ===================== */
class ServoOut {
  private:
    int  _pin;
    int  _ch;
    bool _ready;
  public:
    ServoOut() : _pin(-1), _ch(-1), _ready(false) {}

    // pin：GPIO 号；ch：LEDC 通道号（2.x 内核用得到，3.x 内核忽略）
    void attach(int pin, int ch) {
      _pin = pin;
      _ch  = ch;
#if LEDC_NEW_API
      _ready = ledcAttach(_pin, SERVO_FREQ, SERVO_RES);
#else
      ledcSetup(_ch, SERVO_FREQ, SERVO_RES);
      ledcAttachPin(_pin, _ch);
      _ready = true;
#endif
    }

    // 直接给脉宽，单位 us（用于精细标定行程）
    void writeUs(int us) {
      if (!_ready) return;
      if (us < SERVO_MIN_US) us = SERVO_MIN_US;
      if (us > SERVO_MAX_US) us = SERVO_MAX_US;

      // 占空比 = 脉宽/周期 × (2^分辨率 - 1)
      uint32_t duty = (uint32_t)((uint64_t)us * ((1ULL << SERVO_RES) - 1ULL) / (uint64_t)PWM_PERIOD_US);
#if LEDC_NEW_API
      ledcWrite(_pin, duty);
#else
      ledcWrite(_ch, duty);
#endif
    }

    // 0~180 度
    void writeAngle(int angle) {
      if (angle < MIN_ANGLE) angle = MIN_ANGLE;
      if (angle > 180)       angle = 180;
      int us = SERVO_MIN_US + (int)((long)(SERVO_MAX_US - SERVO_MIN_US) * angle / 180);
      writeUs(us);
    }
};

/* ===================== GLOBAL VARIABLES ===================== */
ServoOut servos[SERVO_COUNT];
int angles[SERVO_COUNT]  = {90, 90, 90, 90, 90};
int targets[SERVO_COUNT] = {90, 90, 90, 90, 90};

unsigned long lastMoveTick = 0;

String serialBuffer = "";

// 本次开机后，是否已响应上位机首次输入补发过帮助。
// 经典 ESP32 + CH340 外置桥，固件读不到“监视器打开”事件，
// 以“收到上位机第一个字符”作为连接兜底触发：补发一次帮助后不再重复。
bool helpRepliedOnce = false;

/* ===================== SETUP ===================== */
void setup() {
  Serial.begin(SERIAL_BAUD);
  delay(200);      // 等串口桥 / USB 枚举完成

  for (int i = 0; i < SERVO_COUNT; i++) {
    servos[i].attach(servoPins[i], i);                 // 通道 0~4
    servos[i].writeAngle(getRealAngle(i, angles[i]));
    delay(30);
  }

  // 启动 WiFi AP 热点 + 网页服务器
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  delay(100);
  webServer.on("/",        handleRootPage);
  webServer.on("/set",     handleSetAngle);
  webServer.on("/all",     handleSetAll);
  webServer.on("/status",  handleStatus);
  webServer.on("/raw",     handleRawCommand);
  webServer.begin();

  printHelpInfo();
  Serial.print("Инициализация завершена, начальные углы:");
  printNumArray(angles, SERVO_COUNT);
  Serial.print("Wi-Fi точка доступа:");
  Serial.println(AP_SSID);
  Serial.print("Веб-интерфейс: http://");
  Serial.println(WiFi.softAPIP());
}

/* ===================== MAIN LOOP ===================== */
void loop() {
  webServer.handleClient();          // 随时响应网页请求（不占舵机节拍）

  unsigned long nowMs = millis();

  if (nowMs - lastMoveTick < moveDelay) {
    return;
  }
  lastMoveTick = nowMs;

  handleSerialInput();
  smoothServoMove();
}

/* ===================== SERVO ANGLE REVERSE CONVERT =====================
 * S2（小臂）内部反转：输出到舵机前把角度取反；
 * 内部 angles[] / targets[] 仍存逻辑角度，串口查询显示的也是逻辑角度。
 */
int getRealAngle(int servoIdx, int inputAngle) {
  if (servoIdx == 2) {
    return 180 - inputAngle;
  }
  return inputAngle;
}

/* ===================== SMOOTH SERVO INTERPOLATION ===================== */
void smoothServoMove() {
  for (int i = 0; i < SERVO_COUNT; i++) {
    if (angles[i] < targets[i]) {
      angles[i] += smoothStep;
      if (angles[i] > targets[i]) angles[i] = targets[i];
    } else if (angles[i] > targets[i]) {
      angles[i] -= smoothStep;
      if (angles[i] < targets[i]) angles[i] = targets[i];
    }
    servos[i].writeAngle(getRealAngle(i, angles[i]));
  }
}

/* ===================== 角度限位与目标设置（串口 / 网页共用） ===================== */
int servoLimit(int idx) {
  return (idx == 4) ? MAX_ANGLE_GRAB : MAX_ANGLE_NORMAL;
}

void setTargetAngle(int idx, int angle) {
  if (idx < 0 || idx >= SERVO_COUNT) return;
  targets[idx] = constrain(angle, MIN_ANGLE, servoLimit(idx));
}

/* ===================== WiFi 网页服务 ===================== */
void handleStatus() {
  String json = "{\"angles\":[";
  for (int i = 0; i < SERVO_COUNT; i++) {
    json += String(angles[i]);
    if (i != SERVO_COUNT - 1) json += ",";
  }
  json += "]}";
  webServer.send(200, "application/json", json);
}

void handleSetAngle() {
  if (!webServer.hasArg("id") || !webServer.hasArg("angle")) {
    webServer.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  int id    = webServer.arg("id").toInt();
  int angle = webServer.arg("angle").toInt();
  setTargetAngle(id, angle);
  webServer.send(200, "application/json", "{\"ok\":true}");
}

void handleSetAll() {
  for (int i = 0; i < SERVO_COUNT; i++) {
    String key = "a" + String(i);
    if (webServer.hasArg(key)) {
      setTargetAngle(i, webServer.arg(key).toInt());
    }
  }
  webServer.send(200, "application/json", "{\"ok\":true}");
}

// 原始文本指令透传：网页自定义指令框把串口协议文本（如 0 60、0 90 90 90 40）
// 直接交给现有指令解析函数，与串口走同一套限位/平滑逻辑。
void handleRawCommand() {
  if (!webServer.hasArg("cmd")) {
    webServer.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  parseSerialCommand(webServer.arg("cmd"));
  handleStatus();
}

void handleRootPage() {
  webServer.send(200, "text/html; charset=utf-8", ARM_WEB_PAGE);
}

/* ===================== SERIAL DATA PROCESS ===================== */
void handleSerialInput() {
  // 上位机接入后发来的第一个字符：自动补发一次帮助（仅本次开机一次）。
  if (Serial.available() > 0 && !helpRepliedOnce) {
    helpRepliedOnce = true;
    printHelpInfo();
    Serial.print("Текущие углы S0,S1,S2,S3,S4:");
    printNumArray(angles, SERVO_COUNT);
  }

  while (Serial.available() > 0) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (serialBuffer.length() > 0) {
        parseSerialCommand(serialBuffer);
        serialBuffer = "";
      }
    } else {
      if ((ch >= '0' && ch <= '9') || ch == ' ' || ch == 'h' || ch == 's') {
        serialBuffer += ch;
      }
    }
  }
}

void parseSerialCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "h" || cmd == "help") {
    printHelpInfo();
    return;
  }
  if (cmd == "s" || cmd == "status") {
    Serial.print("Текущие углы S0,S1,S2,S3,S4:");
    printNumArray(angles, SERVO_COUNT);
    return;
  }

  int parseVals[5] = {0};
  int valCount = 0;
  int splitStart = 0;

  for (int i = 0; i <= cmd.length() && valCount < SERVO_COUNT; i++) {
    if (cmd.charAt(i) == ' ' || i == cmd.length()) {
      String numStr = cmd.substring(splitStart, i);
      if (numStr.toInt() >= 0) {
        parseVals[valCount++] = numStr.toInt();
      }
      splitStart = i + 1;
    }
  }

  if (valCount == 5) {
    for (int i = 0; i < SERVO_COUNT; i++) {
      setTargetAngle(i, parseVals[i]);
    }
    Serial.print("OK, целевые углы:");
    printNumArray(targets, SERVO_COUNT);
    return;
  }

  if (valCount == 1) {
    int setAll = parseVals[0];
    for (int i = 0; i < SERVO_COUNT; i++) {
      setTargetAngle(i, setAll);
    }
    Serial.print("Все приводы установлены на:");
    Serial.println(setAll);
    return;
  }

  if (valCount == 2) {
    int servoId = parseVals[0];
    int setAng  = parseVals[1];
    if (servoId >= 0 && servoId < SERVO_COUNT) {
      setTargetAngle(servoId, setAng);
      Serial.print("Серво ");
      Serial.print(servoId);
      Serial.print(" OK, целевой угол = ");
      Serial.println(targets[servoId]);
      return;
    }
  }

  Serial.println("[ОШИБКА] Команда не распознана. Введите h для справки");
}

/* ===================== SERIAL PRINT UTILS ===================== */
void printHelpInfo() {
  Serial.println("========== ARM5: справка по командам ==========");
  Serial.println("h         эта справка");
  Serial.println("s         текущие углы всех приводов");
  Serial.println("90        все приводы на 90°");
  Serial.println("0 60      привод 0 на 60°");
  Serial.println("0 90 90 90 40  задать все 5 приводов сразу");
  Serial.println("Лимиты: S0–S3 0–180° | S4 захват 0–90°");
  Serial.println("Примечание: S2 (локоть) инвертирован в прошивке");
  Serial.println("Wi-Fi: подключитесь к точке доступа и откройте 192.168.4.1");
  Serial.println("========================================");
}

void printNumArray(int arr[], int len) {
  for (int i = 0; i < len; i++) {
    Serial.print(arr[i]);
    if (i != len - 1) Serial.print(",");
  }
  Serial.println();
}
