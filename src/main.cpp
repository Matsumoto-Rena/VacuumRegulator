#include <M5Stack.h>
#include <Adafruit_MCP4725.h>

#define SDA_Pin   (21)
#define SCL_Pin   (22)

// --- 状態を管理するための定義 ---
typedef enum {
  STANDBY,
  EXPANSION,
  CONTRACTION,
  FINISH,
} Phase;

// 終了理由を管理するための定義
typedef enum {
  REASON_NORMAL,      // 通常終了（カウント到達）
  REASON_LOW_VOLTAGE  // 異常終了（低電圧）
} FinishReason;
Phase phase;

// --- DAC関連の定義 ---
const int I2C_ADDRESS = 0x60;
Adafruit_MCP4725 dac;

// ADCがこの値より低い場合に異常とみなす閾値
#define ADC_LOW_THRESHOLD 500

// --- 制御用の変数 ---
uint16_t value = 0;
int cnt = 0;
int adc_raw = 0;
float voltage = 0.0;

// --- UI関連の定義 ---
const int BTN_X = 80;
const int BTN_Y = 95;
const int BTN_W = 160;
const int BTN_H = 50;
const int TEXT_X = 40;
const int TEXT_Y = 70;
const int TEXT_WIDTH = 240;
const int TEXT_HEIGHT = 100;

TFT_eSprite textSprite = TFT_eSprite(&M5.Lcd);

// --- 関数のプロトタイプ宣言 ---
void drawStartScreen();
void drawFinishScreen(FinishReason reason); // [変更] 終了理由を引数に取る

// ======================================================
//  初期設定
// ======================================================
void setup(void)
{
  Serial.begin(9600);
  M5.begin();
  M5.Power.begin();
  
  adcAttachPin(36);
  analogSetPinAttenuation(36, ADC_11db);

  textSprite.createSprite(TEXT_WIDTH, TEXT_HEIGHT);
  
  if (!dac.begin(I2C_ADDRESS)) {
    Serial.println("MCP4725が見つかりません。");
  } else {
    Serial.println("MCP4725 is ready.");
  }

  phase = STANDBY;
  drawStartScreen();
}

// ======================================================
//  メインループ
// ======================================================
void loop(void)
{
  M5.update();

  switch (phase) {
    case STANDBY:
      if (M5.BtnB.wasPressed()) {
        phase = EXPANSION;
        M5.Lcd.fillScreen(BLACK);
      }
      return;

    // EXPANSIONフェーズにADCチェックを追加
    case EXPANSION:
      value = 2000;
      dac.setVoltage(value, false);
      delay(50); // 電圧が安定し、装置が反応するのを少し待つ

      adc_raw = analogRead(36); // ADC値を読み取る

      // ADC値が閾値より低いかチェック
      if (adc_raw < ADC_LOW_THRESHOLD) {
        phase = FINISH;
        drawFinishScreen(REASON_LOW_VOLTAGE); // 異常終了の画面を描画
        return; // FINISHになったのでループを抜ける
      }
      
      // 問題なければCONTRACTIONへ
      phase = CONTRACTION;
      break;

    case CONTRACTION:
      value = 0;
      cnt++;
      if (cnt >= 10) {
        phase = FINISH;
        drawFinishScreen(REASON_NORMAL); // 通常終了の画面を描画
        return; // FINISHになったのでループを抜ける
      } else {
        phase = EXPANSION;
      }
      break;

    case FINISH:
      return;
  }
  
  // --- 実行中の画面描画 ---
  adc_raw = analogRead(36);
  voltage = (adc_raw / 4095.0) * 3.3;

  textSprite.fillSprite(BLACK);
  textSprite.setTextSize(2);
  textSprite.setTextColor(WHITE);
  textSprite.setCursor(0, 0);

  textSprite.printf("Count   : %d\n\n", cnt);
  textSprite.printf("ADC Raw : %d\n\n", adc_raw);
  textSprite.printf("Voltage : %.2f V\n", voltage);

  textSprite.pushSprite(TEXT_X, TEXT_Y);
  
  dac.setVoltage(value, false);
  delay(500);
}

// --- スタート画面を描画する関数 ---
void drawStartScreen() {
  M5.Lcd.fillScreen(BLACK);
  
  M5.Lcd.fillRoundRect(60, 80, 200, 80, 15, TFT_DARKCYAN);
  M5.Lcd.drawRoundRect(60, 80, 200, 80, 15, TFT_WHITE);

  // [修正] 確実に表示するため、標準フォントを2倍に拡大して使用
  M5.Lcd.setTextColor(WHITE);
  M5.Lcd.setTextSize(2);
  M5.Lcd.drawCentreString("Ready", 160, 115, 4);
  M5.Lcd.setTextSize(1); // 他の描画に影響しないようサイズを元に戻す

  // [修正] 案内文を大きく、見やすいフォントに変更
  M5.Lcd.setTextColor(TFT_LIGHTGREY);
  M5.Lcd.drawCentreString("Push Middle Button", 160, 185, 4);
}

// --- 終了理由によって表示が変わる終了画面 ---
void drawFinishScreen(FinishReason reason) {
  M5.Lcd.fillScreen(BLACK);

  // --- ヘッダー ---
  if (reason == REASON_NORMAL) {
    M5.Lcd.fillRect(0, 0, 320, 50, TFT_GREEN);
    M5.Lcd.setTextColor(BLACK);
    M5.Lcd.drawCentreString("Finished!", 160, 25, 4);
  } else {
    M5.Lcd.fillRect(0, 0, 320, 50, TFT_RED);
    M5.Lcd.setTextColor(WHITE);
    M5.Lcd.drawCentreString("Error!", 160, 25, 4);
  }
  
  M5.Lcd.setTextSize(1);
  
  if (reason == REASON_NORMAL) {
    M5.Lcd.setTextColor(TFT_LIGHTGREY);
    M5.Lcd.drawString("Total Count", 40, 100, 4);
    
    M5.Lcd.setTextColor(TFT_YELLOW);
    M5.Lcd.drawRightString(String(cnt), 280, 140, 7);
  } else {
    // [ここから修正] --- エラー時の表示内容 ---
    M5.Lcd.setTextColor(TFT_ORANGE);
    M5.Lcd.drawCentreString("Low Voltage Detected", 160, 80, 4);

    // 項目名
    M5.Lcd.setTextColor(TFT_LIGHTGREY);
    M5.Lcd.drawString("Count at Fail:", 40, 120, 4);
    M5.Lcd.drawString("ADC Raw Value:", 40, 160, 4);
    
    // 値
    M5.Lcd.setTextColor(WHITE);
    M5.Lcd.drawRightString(String(cnt), 280, 120, 4);
    M5.Lcd.drawRightString(String(adc_raw), 280, 160, 4);
    // [ここまで修正]
  }
}