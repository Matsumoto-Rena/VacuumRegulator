# include <M5Stack.h>

enum ProgramState {
  WAITING,  // 開始待ち状態
  EXPANSION,   // 膨張
  CONTRACTION, // 収縮
  STOP, // 停止
};
ProgramState currentState = WAITING;

const int pwmPin = 3;          // PWMを出力するピン
const int freq = 25000;         // 周波数 (Hz)
const int ledChannel = 0;      // PWMチャンネル
const int resolution = 8;      // 分解能 (8ビット = 2^8 = 256段階)
int cnt; //膨張・収縮で１カウント
const int ADC_PIN = 36;
float current_voltage;
float max_voltage;

// タイマ割り込み用
hw_timer_t *timer = NULL;
bool timer_flag;



void drawWaitingScreen();
void drawRunningScreen();
void drawStopScreen();
float ReadVoltage();
void IRAM_ATTR onTimer();
void drawGraph();
void setupRunningScreen();

void setup() {
  M5.begin();
  M5.Power.begin();

  /* PWM用設定 ----------------------------------------------------*/
  pinMode(pwmPin, OUTPUT);
  ledcSetup(ledChannel, freq, resolution); // 0ch, 25kHz, 8bit
  ledcAttachPin(pwmPin, 0);

  /* DAC用設定 ----------------------------------------------------*/
  pinMode(26, OUTPUT);

  /* ADC用設定 ----------------------------------------------------*/
  // ADCの分解能を設定 (ESP32は12bitなので0-4095)
  analogReadResolution(12);
  // ADCの入力電圧範囲を設定 (ADC_11dbで最大約3.3Vまで測定可能に)
  analogSetPinAttenuation(ADC_PIN, ADC_11db);

  /* タイマ割り込みの設定 ------------------------------------------*/
  timer = timerBegin(0, 80, true);
  timerAttachInterrupt(timer, &onTimer, true);
  timerAlarmWrite(timer, 100000, true);
  timerAlarmEnable(timer);

  /* シリアル通信 (ボーレートは115200) -----------------------------*/
  Serial.begin(115200); 
  Serial.println("ADC Voltage Reader (Serial Output)");
  Serial.println("---------------------------------");

  // 開始待ち画面
  drawWaitingScreen();
}

void loop() {
  
  M5.update();

  switch (currentState) {
    case WAITING:
    if (M5.BtnA.wasPressed()) {
      setupRunningScreen();
      currentState = EXPANSION;
    }
    break;

    case EXPANSION:
//    drawRunningScreen();
    if (M5.BtnC.wasPressed()) {
      currentState = STOP;
    } else {
      ledcWrite(ledChannel, 150);
      currentState = CONTRACTION;
    }
    drawGraph();
    delay(500); 
    break;

    case CONTRACTION:
    if (M5.BtnC.wasPressed()) {
      currentState = STOP;
    } else {
      ledcWrite(ledChannel, 0);

      cnt++;
      // M5.Lcd.setTextDatum(TL_DATUM);
      // M5.Lcd.setTextFont(7);
      // M5.Lcd.setTextColor(YELLOW, DARKCYAN);
      // M5.Lcd.fillRect(110, 80, 150, 50, DARKCYAN); // 前回の数字を消す
      // M5.Lcd.setCursor(110, 80);
      // M5.Lcd.printf("%04d", cnt); // 変数cntの値を表示
      if (cnt >= 10) {
        currentState = STOP;
      } else {
        currentState = EXPANSION;
      }
    }
    drawGraph();
    delay(500); 
    break;

    case STOP:
    ledcWrite(ledChannel, 0);
    drawStopScreen();
    timerStop(timer);
    break;
  }
  
  if (timer_flag) {
    timer_flag = false;

    current_voltage = ReadVoltage();
    if (max_voltage < current_voltage) {
      max_voltage = current_voltage;
    }
  }
}

// =================================================
//  「開始待ち」画面を描画する関数
// =================================================
void drawWaitingScreen() {
  M5.Lcd.fillScreen(BLACK); // 画面を黒で塗りつぶす
  M5.Lcd.setTextColor(WHITE, BLACK); // 文字色を白、背景色を黒に

  // 画面に表示するボタンの枠を描画
  M5.Lcd.drawRoundRect(60, 90, 200, 60, 10, WHITE);
  
  // ボタンの中のテキストを中央揃えで描画
  M5.Lcd.setTextDatum(MC_DATUM); // テキストの基準点を真ん中に設定
  M5.Lcd.setTextFont(4); // 少し大きいフォント
  M5.Lcd.drawString("Press to start", 160, 120); // 画面中央(160,120)に描画

  // 画面下に操作案内のテキストを描画
  M5.Lcd.setTextDatum(BC_DATUM); // 基準点を下部中央に
  M5.Lcd.setTextFont(2); // 少し小さいフォント
  M5.Lcd.drawString("Press Button A", 160, 220);
}

// =================================================
//  グラフ画面を描画する関数
// =================================================
// --- グラフの設定 ---
const int GRAPH_X = 0;      // グラフ表示エリアの左上のX座標
const int GRAPH_Y = 120;    // グラフ表示エリアの左上のY座標
const int GRAPH_W = 320;    // グラフの幅 (M5Stackの画面幅)
const int GRAPH_H = 120;    // グラフの高さ (画面の半分)

// グラフ描画用の変数を準備
int currentX = GRAPH_X;
int prevY = GRAPH_Y + GRAPH_H / 2; // 最初は中央からスタート

void drawGraph() {
  // map()関数を使って、電圧の範囲(0.0-5.0V)をグラフの高さ(GRAPH_H)の範囲に変換
  // 画面のY座標は上が0で下が大きいので、大小関係を逆転させる (5.0V -> 0, 0.0V -> GRAPH_H)
  int currentY = map(current_voltage * 100, 0, 500, GRAPH_Y + GRAPH_H, GRAPH_Y);
  
  // 1つ前の点(currentX, prevY)から現在の点(currentX + 1, currentY)へ線を引く
  M5.Lcd.drawLine(currentX, prevY, currentX + 1, currentY, GREEN);

  // 座標の更新
  prevY = currentY; // 現在の点を次の描画のために保存
  currentX++;       // X座標を右へ1ピクセル移動

  // スクロール処理
  // X座標がグラフの右端に到達したら
  if (currentX >= GRAPH_X + GRAPH_W) {
    currentX = GRAPH_X; // X座標を左端に戻す
    // グラフエリア全体を一度クリアする
    M5.Lcd.fillRect(GRAPH_X, GRAPH_Y, GRAPH_W, GRAPH_H, BLACK);
  }

  // --- おまけ：現在の電圧値を画面上部に表示 ---
  M5.Lcd.setCursor(10, 10);
  M5.Lcd.printf("Voltage: %.3f V ", current_voltage);

  M5.update();
}

// =================================================
//  「実行中」画面を描画する関数
// =================================================
void drawStopScreen() {
  M5.Lcd.fillScreen(BLACK); // 画面を黒で塗りつぶす
  M5.Lcd.setTextColor(WHITE, BLACK); // 文字色を白、背景色を黒に

  // 画面に表示するボタンの枠を描画
  M5.Lcd.drawRoundRect(60, 90, 200, 60, 10, WHITE);
  
  // ボタンの中のテキストを中央揃えで描画
  M5.Lcd.setTextDatum(MC_DATUM); // テキストの基準点を真ん中に設定
  M5.Lcd.setTextFont(4); // 少し大きいフォント
  M5.Lcd.drawString("Stoped", 160, 120); // 画面中央(160,120)に描画

  // 画面下に操作案内のテキストを描画
  M5.Lcd.setTextDatum(BC_DATUM); // 基準点を下部中央に
  M5.Lcd.setTextFont(2); // 少し小さいフォント
  M5.Lcd.drawString("Press Reset Button to Restart", 160, 220);
}

void setupRunningScreen() {
  M5.Lcd.fillScreen(BLACK);
  // グラフエリアの枠線を描画
  M5.Lcd.drawRect(GRAPH_X, GRAPH_Y, GRAPH_W, GRAPH_H, WHITE);
}

float ReadVoltage () {
    // 指定したピンからアナログ値を読み取る (0〜4095の範囲)
  int rawValue = analogRead(ADC_PIN);
  
  // 読み取った値を電圧に変換する
  float voltage = rawValue * (3.0 / 4095.0) * 5.0 / 3.0;

  return voltage;
}

// 割り込み処理
void IRAM_ATTR onTimer()
{
  timer_flag = true;
}
