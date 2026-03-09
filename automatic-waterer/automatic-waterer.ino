#include <WiFi.h>
#include <HTTPClient.h>
#include "config.h"

// ==========================================
//  ユーザー設定エリア (ここを書き換えてください)
// ==========================================

// 1. Wi-Fiの設定
const char* ssid     = WIFI_SSID;      
const char* password = WIFI_PASSWORD;  

// 2. Discord Webhook URL (https://discord.com/api/webhooks/...)
const char* discord_webhook_url = DISCORD_WEBHOOK_URL;

// 3. ピン配置の設定 (回路図に準拠)
const int PIN_SOIL_SENSOR  = 35; // 土壌湿度センサー (ADC1)
const int PIN_WATER_LEVEL  = 34; // 水位センサー (ADC1 / Digital)
const int PIN_RELAY_PUMP   = 13; // リレー制御 (出力)
const int PIN_BATTERY      = 33; // 電池電圧計測用 (※追加配線する場合。なければ無視でOK)

// 4. 水やりの設定
const int SOIL_DRY_THRESHOLD = 2000; // 土が乾いたと判定する数値 (0~4095, 値が大きいほど乾燥)
                                     // ※センサーによって逆の場合があるので、シリアルモニタで確認して調整してください
const int WATERING_TIME_SEC  = 5;    // ポンプを動かす時間 (秒)
const int PUMP_RATE_ML_SEC   = 20;   // ポンプの1秒あたりの水量(ml) ※推定値。ポンプの仕様書を見て調整

// 5. 監視間隔 (ミリ秒)
const long INTERVAL_MS = 60000; // 1分ごとにチェック (テスト用)
                                // 本番運用では 3600000 (1時間) などに長くしてください

// ==========================================

void setup() {
  Serial.begin(115200);

  // ピンの初期化
  pinMode(PIN_SOIL_SENSOR, INPUT);
  pinMode(PIN_WATER_LEVEL, INPUT); // センサーの仕様によりINPUT_PULLUPが必要な場合あり
  pinMode(PIN_BATTERY, INPUT);
  pinMode(PIN_RELAY_PUMP, OUTPUT);
  digitalWrite(PIN_RELAY_PUMP, LOW); // 最初はOFF

  // Wi-Fi接続
  Serial.print("Wi-Fiに接続中...");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi接続完了！");

  // 起動通知
  sendDiscord("🟢 システムが起動しました。センサー監視を開始します。");
}

void loop() {
  // --- 1. センサー値の読み取り ---
  int soilValue = analogRead(PIN_SOIL_SENSOR); // 土壌湿度 (0-4095)
  int waterLevelState = digitalRead(PIN_WATER_LEVEL); // 水位 (HIGH/LOW)
  
  // 電池電圧の計算 (3.3V基準, 12bit分解能)
  // ※配線していない場合は不正確な値になります
  int batteryRaw = analogRead(PIN_BATTERY); 
  float batteryVoltage = (batteryRaw / 4095.0) * 3.3; 
  // 必要に応じて分圧抵抗の係数を掛ける (直結なら不要だが3.3V以上は禁止)

  Serial.print("土壌湿度: "); Serial.print(soilValue);
  Serial.print(" / 水位: "); Serial.print(waterLevelState);
  Serial.print(" / 電池: "); Serial.println(batteryVoltage);


  // --- 2. 水位チェック (水切れ防止) ---
  // センサーの仕様によりますが、ここでは「LOW(0) = 水なし」と仮定します
  // ※もし水があるのに警告が出る場合は、HIGHとLOWを逆にしてください
  if (waterLevelState == LOW) { // 水がない！
    Serial.println("警告: 水がありません！");
    sendDiscord("⚠️ 【警告】タンクの水が空です！ポンプを停止します。給水してください。");
  } 
  
  // --- 3. 電池残量チェック ---
  else if (batteryVoltage < 2.2 && batteryVoltage > 0.5) { 
    // 2.2Vを下回ったら警告 (0.5V以下は未接続とみなして無視)
    sendDiscord("🪫 【警告】電池残量が少なくなっています。交換してください。");
  }

  // --- 4. 水やり判定 ---
  else if (soilValue > SOIL_DRY_THRESHOLD) { // 土が乾いている (閾値を超えた)
    Serial.println("土が乾燥しています。水やりを開始します...");
    
    // 水やり実行
    digitalWrite(PIN_RELAY_PUMP, HIGH); // リレーON (ポンプON)
    delay(WATERING_TIME_SEC * 1000);    // 指定秒数待つ
    digitalWrite(PIN_RELAY_PUMP, LOW);  // リレーOFF (ポンプOFF)

    // 水量計算
    int waterAmount = WATERING_TIME_SEC * PUMP_RATE_ML_SEC;

    // Discord通知メッセージ作成
    String message = "💧 水やりを行いました。\n";
    message += "・給水時間: " + String(WATERING_TIME_SEC) + "秒\n";
    message += "・推定水量: 約" + String(waterAmount) + "ml\n";
    message += "・土壌値: " + String(soilValue);
    
    sendDiscord(message);
    
    // 水やり後は、土に水が染み込むまで少し待機 (連続動作防止)
    delay(30000); 
  }

  // --- 5. 待機 ---
  delay(INTERVAL_MS);
}

// --- Discord送信関数 ---
void sendDiscord(String content) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(discord_webhook_url);
    http.addHeader("Content-Type", "application/json");

    // JSONデータの作成 (エスケープ処理に注意)
    String json_payload = "{\"content\": \"" + content + "\"}";
    
    int httpResponseCode = http.POST(json_payload);
    
    if (httpResponseCode > 0) {
      Serial.println("Discord通知成功");
    } else {
      Serial.print("Discord通知エラー: ");
      Serial.println(httpResponseCode);
    }
    http.end();
  } else {
    Serial.println("Wi-Fi未接続のため通知できません");
  }
}