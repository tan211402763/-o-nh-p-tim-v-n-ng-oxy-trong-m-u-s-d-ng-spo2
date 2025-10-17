#include <Arduino.h> 
#include <map>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
WebServer webServer(80);
WebSocketsServer webSocket = WebSocketsServer(81);
#include "homePage.h"
#include "fingerPage.h"
#include "userPage.h"
#include "loginPage.h"
#include <Adafruit_Fingerprint.h>
Adafruit_Fingerprint finger = Adafruit_Fingerprint(&Serial2);
int nextFingerID; //ID tiếp theo để lưu trữ vân tay
bool exitState = 0;
#define buzzer 14
#define btnSetup 13
#define btnMakeSheet 13
bool btnMakeSheetState=HIGH;
int runMode = 0;
unsigned long timePressBtn = millis();
unsigned long timeDelay = millis();
String ssid = "...";//TÊN WIFI VÀ MẬT KHẨU WIFI SẼ KẾT NỐI
String pass = "...";
String maHocSinh;
std::vector<int> fingerIDTemp;
bool getUserList=0;
String Web_App_URL = "https://script.google.com/macros/s/AKfycbxVfcOiF33aURVIbL4EOaERzWRiotuCdQxbxuz-Hdm-QJ8BGmwSuDCi3G7ERXuWoBI8/exec";
struct student{
  char code[9];
  char name[30];
};

#include <LCDI2C_Multilingual.h>
LCDI2C_Vietnamese lcd(0x27, 16, 2);

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(1,0);
  lcd.print("Đang thiết lập");
  lcd.setCursor(3,1);
  lcd.print("hệ thống!");

  pinMode(buzzer,OUTPUT);
  pinMode(btnSetup,INPUT_PULLUP);
  pinMode(btnMakeSheet,INPUT_PULLUP);
  attachInterrupt(btnSetup,handleBtnSetup,FALLING);
  finger.begin(57600);
  // if (finger.verifyPassword()) {
  //   Serial.println("Found fingerprint sensor!");
  //   finger.getParameters();
  //   if (finger.getTemplateCount() == FINGERPRINT_OK) {
  //     Serial.print("Number of stored fingerprints: ");
  //     Serial.print(finger.templateCount);
  //     Serial.println("/"+String(finger.capacity));
  //   } else {
  //     Serial.println("Error reading template count.");
  //   }
  //   readFingerID();
  // } else {
  //   Serial.println("Did not find fingerprint sensor :(");
  //   while (1) { delay(1); }
  // }

  // Khởi tạo LittleFS
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS Mount Failed");
    return;
  }
  // Tạo tệp JSON nếu chưa tồn tại
  if (!LittleFS.exists("/login.json")) {
    File file = LittleFS.open("/login.json", "w");
    if (!file) {
      Serial.println("Failed to create file");
      return;
    }
    String temp = R"json({"admin":"admin"})json";
    file.print(temp); // Tạo một mảng JSON mặc định
    file.close();
  }
  // Tạo tệp JSON nếu chưa tồn tại
  if (!LittleFS.exists("/userlist.json")) {
    File file = LittleFS.open("/userlist.json", "w");
    if (!file) {
      Serial.println("Failed to create file");
      return;
    }
    file.print("{}"); // Tạo một mảng JSON rỗng
    file.close();
  }
  // String json = R"json({"HS01":"Nguyễn Văn A","HS02":"Lê Thị B","HS03":"Huỳnh Thị B"})json";
  // writeFile("/userlist.json", json);

  // Tạo tệp JSON nếu chưa tồn tại
  if (!LittleFS.exists("/fingerlist.json")) {
    File file = LittleFS.open("/fingerlist.json", "w");
    if (!file) {
      Serial.println("Failed to create file");
      return;
    }
    file.print("{}"); // Tạo một mảng JSON rỗng
    file.close();
  }
  //json = R"json({"1":"HS01", "2":"HS01", "3":"HS02"})json";
  //writeFile("/fingerlist.json", json);

  // Tạo tệp JSON nếu chưa tồn tại
  if (!LittleFS.exists("/fingeridtemp.json")) {
    File file = LittleFS.open("/fingeridtemp.json", "w");
    if (!file) {
      Serial.println("Failed to create file");
      return;
    }
    file.print("[]"); // Tạo một mảng JSON rỗng
    file.close();
  }
  String json = readFile("/fingeridtemp.json");
  Serial.println("Finger id temp:"+json);
  DynamicJsonDocument doc(200);
  DeserializationError error = deserializeJson(doc, json);
  if (error) {
    Serial.print(F("deserializeJson() failed: "));
    Serial.println(error.f_str());
    return;
  }
  JsonArray jsonArray = doc.as<JsonArray>();
  for (JsonVariant v : jsonArray) {
    fingerIDTemp.push_back(v.as<int>()); //Nạp các id đã xóa vào vector
  }

  WiFi.mode(WIFI_OFF);
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.onEvent(WiFiEvent);
  WiFi.begin(ssid, pass);
}

void loop() {
  if(digitalRead(btnMakeSheet)==LOW){
    if(btnMakeSheetState==HIGH){
      makeLogSheet();
      delay(200);
      btnMakeSheetState=LOW;
    }
  }else{
    btnMakeSheetState=HIGH;
  }

  if(getUserList==0){
    if(WiFi.status() == WL_CONNECTED){
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("IP kết nối web:");
      lcd.setCursor(0,1);
      lcd.print(WiFi.localIP().toString());
      delay(3000);
      readGoogleSheet();
      getUserList=1;
    }
  }
  webServer.handleClient();
  webSocket.loop();

  if(digitalRead(btnSetup)==LOW){
    Serial.println("Push 5 second for clear finger!");
    delay(1000);
    if(millis()-timePressBtn>10000){
      beep(5,80);
      finger.emptyDatabase();
      Serial.println("Delete fingerprint success!");
      writeFile("/fingeridtemp.json","[]");
      writeFile("/fingerlist.json","{}");
      ESP.restart();
    }
  }else{
    if(runMode==1){
      getFingerprintEnroll();
    }else if(runMode==0){
      getFingerprintID();
    }
  }
}
//==========================================
//------------Chương trình con--------------
void readGoogleSheet() {
  lcd.clear();
  lcd.setCursor(1,0);
  lcd.print("Đang đọc danh");
  lcd.setCursor(0,1);
  lcd.print("sách từ sheet..!");
  String Read_Data_URL = Web_App_URL + "?sts=read";
  Serial.println();
  Serial.println("-------------");
  Serial.println("Read data from Google Spreadsheet...");
  Serial.print("URL : ");
  Serial.println(Read_Data_URL);

  HTTPClient http;
  // HTTP GET Request.
  http.begin(Read_Data_URL.c_str());
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  // Gets the HTTP status code.
  int httpCode = http.GET(); 
  Serial.print("HTTP Status Code : ");
  Serial.println(httpCode);

  // Getting response from Google Sheet.
  if (httpCode == 200) {
    String payload;
    payload = http.getString();    
    Serial.println("Payload : " + payload); 

    // Tính số lượng phần tử trong payload
    int elementCount = 0;
    for (int i = 0; i < payload.length(); i++) {
      if (payload.charAt(i) == ',') {
        elementCount++;
      }
    }
    elementCount = (elementCount / 2) + 1;  // Mỗi sinh viên có hai phần tử (code và name)

    // Tạo mảng cấu trúc student
    student students[elementCount];

    // Tách chuỗi payload và lưu vào mảng cấu trúc
    int index = 0;
    int start = 0;
    int end = payload.indexOf(',');

    while (end != -1 && index < elementCount) {
      // Kiểm tra và bỏ qua giá trị null hoặc chuỗi rỗng
      String code = payload.substring(start, end);
      if (code.length() > 0) {
        code.toCharArray(students[index].code, sizeof(students[index].code));
        start = end + 1;
        end = payload.indexOf(',', start);
        
        if (end == -1) {
          String name = payload.substring(start);
          if (name.length() > 0) {
            name.toCharArray(students[index].name, sizeof(students[index].name));
            index++;
          }
        } else {
          String name = payload.substring(start, end);
          if (name.length() > 0) {
            name.toCharArray(students[index].name, sizeof(students[index].name));
            start = end + 1;
            end = payload.indexOf(',', start);
            index++;
          }
        }
      } else {
        start = end + 1;
        end = payload.indexOf(',', start);
      }
    }

    DynamicJsonDocument doc(1024);
    // In kết quả ra Serial Monitor
    for (int i = 0; i < index; i++) {
      // Serial.print("Student Code: ");
      // Serial.println(students[i].code);
      // Serial.print("Student Name: ");
      // Serial.println(students[i].name);
      doc[String(students[i].code)] = String(students[i].name);
    }
    String json;
    serializeJson(doc, json);
    writeFile("/userlist.json",json);
    Serial.println(json);
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Đọc danh sách");
    lcd.setCursor(2,1);
    lcd.print("thành công!");
    delay(2000);
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Vui lòng quét");
    lcd.setCursor(4,1);
    lcd.print("vân tay!");
  } else {
    Serial.println("Error on HTTP request");
  }
  http.end();
}

void makeLogSheet(){
  lcd.clear();
  lcd.setCursor(1,0);
  lcd.print("Đang tạo danh");
  lcd.setCursor(2,1);
  lcd.print("sách mới...!");
  String Send_Data_URL = Web_App_URL + "?sts=makelog";
  // Initialize HTTPClient as "http".
  HTTPClient http;
  // HTTP GET Request.
  http.begin(Send_Data_URL.c_str());
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  // Gets the HTTP status code.
  int httpCode = http.GET(); 
  Serial.print("HTTP Status Code : ");
  Serial.println(httpCode);
  // Getting response from google sheets.
  String payload;
  if (httpCode == 200) {
    payload = http.getString();
    Serial.println("Payload : " + payload);    
    beep(3,80);
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Tạo danh sách");
    lcd.setCursor(2,1);
    lcd.print("thành công!");
    delay(2000);
  }else{
    beep(2,500);
  }
  http.end();
  lcd.clear();
  lcd.setCursor(1,0);
  lcd.print("Vui lòng quét");
  lcd.setCursor(4,1);
  lcd.print("vân tay!");
  runMode = 0;
}

void writeLogSheet(String code){
  String Send_Data_URL = Web_App_URL + "?sts=writelog";
  Send_Data_URL += "&code=" + urlencode(code);
  Serial.println();
  Serial.println("-------------");
  Serial.println("Send data to Google Spreadsheet...");
  Serial.print("URL : ");
  Serial.println(Send_Data_URL);
  // Initialize HTTPClient as "http".
  HTTPClient http;

  // HTTP GET Request.
  http.begin(Send_Data_URL.c_str());
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  // Gets the HTTP status code.
  int httpCode = http.GET(); 
  Serial.print("HTTP Status Code : ");
  Serial.println(httpCode);

  // Getting response from google sheets.
  String payload;
  if (httpCode == 200) {
    payload = http.getString();
     Serial.println("Payload : " + payload);  
    if(payload=="ok"){
      lcd.clear();
      lcd.setCursor(1,0);
      lcd.print("Đã điểm danh");
      lcd.setCursor(2,1);
      lcd.print("thành công!");
      beep(2,80);
    }else{
      lcd.clear();
      lcd.setCursor(1,0);
      lcd.print("Đã điểm danh");
      lcd.setCursor(2,1);
      lcd.print("thất bại!");
      beep(2,500);
    }
  }else{
    Serial.println("Error!");
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Đã điểm danh");
    lcd.setCursor(2,1);
    lcd.print("thất bại!");
    beep(2,500);
  }
  http.end();
  delay(1000);  
  lcd.clear();
  lcd.setCursor(1,0);
  lcd.print("Vui lòng quét");
  lcd.setCursor(4,1);
  lcd.print("vân tay!");
}

String urlencode(String str) {
  String encodedString = "";
  char c;
  char code0;
  char code1;
  char code2;
  for (int i = 0; i < str.length(); i++) {
    c = str.charAt(i);
    if (c == ' ') {
      encodedString += '+';
    } else if (isalnum(c)) {
      encodedString += c;
    } else {
      code1 = (c & 0xf) + '0';
      if ((c & 0xf) > 9) {
        code1 = (c & 0xf) - 10 + 'A';
      }
      c = (c >> 4) & 0xf;
      code0 = c + '0';
      if (c > 9) {
        code0 = c - 10 + 'A';
      }
      code2 = '\0';
      encodedString += '%';
      encodedString += code0;
      encodedString += code1;
    }
    yield();
  }
  return encodedString;
}

void saveFingerIDTemp(){
  DynamicJsonDocument doc(200);
  JsonArray jsonArray = doc.to<JsonArray>();
  for (int key : fingerIDTemp) {
    jsonArray.add(key);
  }
  String json="";
  serializeJson(doc, json);
  writeFile("/fingeridtemp.json",json);
  Serial.println(json);
}
String readFile(String path){
  // Đọc dữ liệu từ tệp
  String data="";
  File file = LittleFS.open(path, "r");
  if (!file) {
    Serial.println("Failed to open file for reading");
    return "";
  }
  while (file.available()) {
    data += char(file.read());
  }
  file.close();
  //Serial.println("Data:"+data);
  return data;
}

bool writeFile(String path, String str){
  File file = LittleFS.open(path, "w");
  if (!file) {
    Serial.println("Failed to open file for writing");
    return false;
  }
  file.println(str);
  file.close();
  return true;
}

void WiFiEvent(WiFiEvent_t event) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      Serial.println("Connected To The WiFi Network");
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      Serial.print("Local ESP32 IP: ");
      Serial.println(WiFi.localIP());
      setupWebserver();
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      Serial.println("Disconnected From WiFi Network");
      WiFi.begin(ssid, pass);
      break;
    default:
      break;
  }
}

void setupWebserver(){
  webServer.on("/",[]{
    runMode==0; //Chế độ quét vân tay
    webServer.send(200, "text/html", homePage);
  });
  webServer.on("/makeLog",[]{
    runMode==0;
    makeLogSheet();
    webServer.send(200, "text/html", "Đã tạo danh sách điểm danh mới!");
  });
  webServer.on("/fingerlist",[]{
    lcd.clear();
    lcd.setCursor(2,0);
    lcd.print("Cài đặt dấu");
    lcd.setCursor(4,1);
    lcd.print("vân tay!");
    runMode==2; //Chế độ cài đặt vân tay
    webServer.send(200, "text/html", fingerPage);
  });
  webServer.on("/login",[]{
    runMode==2; //Chế độ cài đặt vân tay
    webServer.send(200, "text/html", loginPage);
  });
  webServer.on("/checkLogin",[]{
    String username = webServer.arg("username");
     String password = webServer.arg("password");
    String str="";
    DynamicJsonDocument doc(200);
    String json = readFile("/login.json");
    DeserializationError error = deserializeJson(doc, json);
    if (error) {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
      return;
    }
    JsonObject obj = doc.as<JsonObject>();
    bool hasTime = obj.containsKey(username);
    if(hasTime){
      str = doc[username].as<String>();
      if(str==password){
        str = "OK";
      }else{
        str = "Tên đăng nhập hoặc mật khẩu không đúng!";
      }
    }else{
      str = "Tên đăng nhập hoặc mật khẩu không đúng!";
    }
    webServer.send(200, "text/plain", str);
  });
  webServer.on("/getLogin",[]{
    String str = readFile("/login.json");
    webServer.send(200, "application/json", str);
  });
  webServer.on("/addLogin",[]{
    String username = webServer.arg("username");
    String password = webServer.arg("password");
    DynamicJsonDocument doc(200);
    String json = readFile("/login.json");
    DeserializationError error = deserializeJson(doc, json);
    if (error) {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
      return;
    }
    doc[username] = password;
    json = "";
    serializeJson(doc, json);
    Serial.println(json);
    writeFile("/login.json",json);

    String str = "Đã thêm thành công!";
    webServer.send(200, "text/plain", str);
  });
  webServer.on("/deleteLogin",[]{
    String username = webServer.arg("username");
    DynamicJsonDocument doc(200);
    String json = readFile("/login.json");
    DeserializationError error = deserializeJson(doc, json);
    if (error) {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
      return;
    }
    JsonObject obj = doc.as<JsonObject>();
    obj.remove(username);
    json = "";
    serializeJson(doc, json);
    Serial.println(json);
    writeFile("/login.json",json);
    String str = "Đã xóa dữ liệu!";
    webServer.send(200, "text/plain", str);
  });
  webServer.on("/userlist",[]{
    runMode==2; //Chế độ cài đặt vân tay
    webServer.send(200, "text/html", userPage);
  });
  webServer.on("/getUserList",[]{
    String str = readFile("/userlist.json");
    webServer.send(200, "application/json", str);
  });
  webServer.on("/getFingerList",[]{
    Serial.println("Read finger list...!");
    String str = readFile("/fingerlist.json");
    Serial.println("Finger list:"+str);
    DynamicJsonDocument doc(200);
    DeserializationError error = deserializeJson(doc, str);
    if (error) {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
      return;
    }
    // Tạo một map để lưu số lần xuất hiện của mỗi giá trị
    std::map<String, int> valueCount;
    // Duyệt qua các phần tử và đếm số lần xuất hiện của mỗi giá trị
    for (JsonPair kv : doc.as<JsonObject>()) {
      String value = kv.value().as<String>();
      if (valueCount.find(value) == valueCount.end()) {
        valueCount[value] = 1;
      } else {
        valueCount[value]++;
      }
    }
    DynamicJsonDocument resultDoc(200);
    for (auto const& pair : valueCount) {
      String name = getName(pair.first);
      JsonArray array = resultDoc.createNestedArray(pair.first);
      array.add(name);
      array.add(pair.second);
    }
    // In chuỗi JSON ra Serial
    String resultJson;
    serializeJson(resultDoc, resultJson);
    Serial.println(resultJson);
    webServer.send(200, "application/json", resultJson);
  });
  webServer.on("/addFinger",[]{
    maHocSinh= webServer.arg("mahs");
    runMode = 1;
    String str = "Vui lòng quét vân tay!";
    webServer.send(200, "text/plain", str);
  });
  webServer.on("/deleteFinger",[]{
    String mahs = webServer.arg("mahs");
    DynamicJsonDocument doc(200);
    String json = readFile("/fingerlist.json");
    DeserializationError error = deserializeJson(doc, json);
    if (error) {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
      return;
    }
    for (JsonPair kv : doc.as<JsonObject>()) {
      if(doc[kv.key()]==mahs){
        int id = String(kv.key().c_str()).toInt();
        uint8_t p = -1;
        p = finger.deleteModel(id);
        if (p == FINGERPRINT_OK) {
          Serial.println("Deleted!");
        } else if (p == FINGERPRINT_PACKETRECIEVEERR) {
          Serial.println("Communication error");
        } else if (p == FINGERPRINT_BADLOCATION) {
          Serial.println("Could not delete in that location");
        } else if (p == FINGERPRINT_FLASHERR) {
          Serial.println("Error writing to flash");
        } else {
          Serial.print("Unknown error: 0x"); Serial.println(p, HEX);
        }
        fingerIDTemp.push_back(id);
        doc.remove(kv.key());
      }
    }
    json = "";
    serializeJson(doc, json);
    Serial.println(json);
    writeFile("/fingerlist.json",json);
    saveFingerIDTemp();
    String str = "Đã xóa dữ liệu!";
    webServer.send(200, "text/plain", str);
  });
  webServer.on("/checkUser",[]{
    String mahs = webServer.arg("mahs");
    String str="";
    DynamicJsonDocument doc(200);
    String json = readFile("/userlist.json");
    DeserializationError error = deserializeJson(doc, json);
    if (error) {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
      return;
    }
    JsonObject obj = doc.as<JsonObject>();
    bool hasTime = obj.containsKey(mahs);
    if(hasTime){
      str = doc[mahs].as<String>();
    }
    webServer.send(200, "text/plain", str);
  });
  webServer.onNotFound([]{
    webServer.send(404,"text/plain","Not found");
  });
  webServer.begin();
  webSocket.begin();
  Serial.println("Webserver initialized");
}

String getName(String key){
  String json = readFile("/userlist.json");
  Serial.println("User list:"+json);
  DynamicJsonDocument doc(200);
  DeserializationError error = deserializeJson(doc, json);
  if (error) {
    Serial.print(F("deserializeJson() failed: "));
    Serial.println(error.f_str());
  }
  JsonObject obj = doc.as<JsonObject>();
  bool hasTime = obj.containsKey(key);
  if(hasTime){
    return doc[key];
  }
  return "";
}

IRAM_ATTR void handleBtnSetup(){
  exitState=1;
  if(millis()-timeDelay>500){   
    // if(runMode==0){
    //   runMode=1;
    // }else{
    //   runMode=0;
    // }
    timePressBtn = millis();
    timeDelay = millis();
  }
}
void beep(int n, int d){
  for(int i=0;i<n;i++){
    digitalWrite(buzzer,HIGH);
    delay(d);
    digitalWrite(buzzer,LOW);
    delay(d);
  }
}
void readFingerID() {
  Serial.println("Reading stored fingerprint IDs...");
  uint16_t id;
  for (id = 1; id <= finger.capacity; id++) {
    if (finger.loadModel(id) == FINGERPRINT_OK) {
      Serial.print("ID used: "); Serial.println(id);
      nextFingerID = id;
    }
  }
  nextFingerID = nextFingerID + 1;
  Serial.println("Next finger ID: "+ String(nextFingerID));
}

uint8_t getFingerprintEnroll() {
  int p = -1;
  Serial.println("Waiting for valid finger to enroll!");
  webSocket.broadcastTXT("Quét vân tay lần 1!");
  lcd.clear();
  lcd.setCursor(2,0);
  lcd.print("Quét vân tay");
  lcd.setCursor(3,1);
  lcd.print("lần 1...!");
  while(p != FINGERPRINT_OK){
    if(exitState==1){
      exitState=0;
      return 0;
    }
    p = finger.getImage();
    switch (p) {
    case FINGERPRINT_OK:
      Serial.println("Image taken");
      beep(1,200);
      break;
    case FINGERPRINT_NOFINGER:
      Serial.print(".");
      break;
    case FINGERPRINT_PACKETRECIEVEERR:
      Serial.println("Communication error");
      break;
    case FINGERPRINT_IMAGEFAIL:
      Serial.println("Imaging error");
      break;
    default:
      Serial.println("Unknown error");
      break;
    }
  }

  // OK success!

  p = finger.image2Tz(1);
  switch (p) {
    case FINGERPRINT_OK:
      Serial.println("Image converted");
      break;
    case FINGERPRINT_IMAGEMESS:
      Serial.println("Image too messy");
      return p;
    case FINGERPRINT_PACKETRECIEVEERR:
      Serial.println("Communication error");
      return p;
    case FINGERPRINT_FEATUREFAIL:
      Serial.println("Could not find fingerprint features");
      return p;
    case FINGERPRINT_INVALIDIMAGE:
      Serial.println("Could not find fingerprint features");
      return p;
    default:
      Serial.println("Unknown error");
      return p;
  }

  p = finger.fingerSearch();
  if (p == FINGERPRINT_OK) {
    Serial.println("Found a print match!");
    webSocket.broadcastTXT("Vân tay đã tồn tại!");
    lcd.clear();
    lcd.setCursor(2,0);
    lcd.print("Vân tay đã");
    lcd.setCursor(3,1);
    lcd.print("tồn tại!");
    beep(2,500);
    return p;
  }
  webSocket.broadcastTXT("Quét thành công!");
  Serial.println("Remove finger");
  p = 0;
  while (p != FINGERPRINT_NOFINGER) {
    if(exitState==1){
      exitState=0;
      return 0;
    }
    p = finger.getImage();
  }

  p = -1;
  Serial.println("Place same finger again");
  webSocket.broadcastTXT("Quét vân tay lần 2!");
  lcd.clear();
  lcd.setCursor(2,0);
  lcd.print("Quét vân tay");
  lcd.setCursor(3,1);
  lcd.print("lần 2...!");
  while (p != FINGERPRINT_OK) {
    if(exitState==1){
      exitState=0;
      return 0;
    }
    p = finger.getImage();
    switch (p) {
    case FINGERPRINT_OK:
      Serial.println("Image taken");
      beep(1,200);
      break;
    case FINGERPRINT_NOFINGER:
      Serial.print(".");
      break;
    case FINGERPRINT_PACKETRECIEVEERR:
      Serial.println("Communication error");
      break;
    case FINGERPRINT_IMAGEFAIL:
      Serial.println("Imaging error");
      break;
    default:
      Serial.println("Unknown error");
      break;
    }
  }

  // OK success!

  p = finger.image2Tz(2);
  switch (p) {
    case FINGERPRINT_OK:
      Serial.println("Image converted");
      break;
    case FINGERPRINT_IMAGEMESS:
      Serial.println("Image too messy");
      return p;
    case FINGERPRINT_PACKETRECIEVEERR:
      Serial.println("Communication error");
      return p;
    case FINGERPRINT_FEATUREFAIL:
      Serial.println("Could not find fingerprint features");
      return p;
    case FINGERPRINT_INVALIDIMAGE:
      Serial.println("Could not find fingerprint features");
      return p;
    default:
      Serial.println("Unknown error");
      return p;
  }
  // OK converted!
  Serial.print("Creating model");
  p = finger.createModel();
  if (p == FINGERPRINT_OK) {
    Serial.println("Prints matched!");
  } else if (p == FINGERPRINT_PACKETRECIEVEERR) {
    Serial.println("Communication error");
    return p;
  } else if (p == FINGERPRINT_ENROLLMISMATCH) {
    Serial.println("Fingerprints did not match");
    webSocket.broadcastTXT("Vân tay không khớp!");
    lcd.clear();
    lcd.setCursor(2,0);
    lcd.print("Vân tay quét");
    lcd.setCursor(3,1);
    lcd.print("không khớp!");
    beep(3,500);
    return p;
  } else {
    Serial.println("Unknown error");
    return p;
  }

  int fingerID;
  if(fingerIDTemp.empty()){
    fingerID = nextFingerID;
    nextFingerID++;
    Serial.println("Next ID:"+String(nextFingerID));
  }else{
    fingerID = fingerIDTemp.back();
    fingerIDTemp.pop_back();
    saveFingerIDTemp();
  }
  Serial.print("ID "); Serial.println(fingerID);
  p = finger.storeModel(fingerID);
  if (p == FINGERPRINT_OK) {
    Serial.println("Stored!");
    String json = readFile("/fingerlist.json");
    DynamicJsonDocument doc(200);
    DeserializationError error = deserializeJson(doc, json);
    if (error) {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
    }
    doc[String(fingerID)] = maHocSinh;
    json = "";
    serializeJson(doc, json);
    Serial.println(json);
    writeFile("/fingerlist.json",json);
    webSocket.broadcastTXT("Đã lưu vân tay thành công!");
    runMode=0;
    lcd.clear();
    lcd.setCursor(2,0);
    lcd.print("Đã lưu vân");
    lcd.setCursor(0,1);
    lcd.print("tay thành công!");
    beep(2,200);
  } else if (p == FINGERPRINT_PACKETRECIEVEERR) {
    Serial.println("Communication error");
    return p;
  } else if (p == FINGERPRINT_BADLOCATION) {
    Serial.println("Could not store in that location");
    return p;
  } else if (p == FINGERPRINT_FLASHERR) {
    Serial.println("Error writing to flash");
    return p;
  } else {
    Serial.println("Unknown error");
    return p;
  }

  return true;
}

uint8_t getFingerprintID() {
  uint8_t p = finger.getImage();
  switch (p) {
    case FINGERPRINT_OK:
      Serial.println("Image taken");
      break;
    case FINGERPRINT_NOFINGER:
      //Serial.println("No finger detected");
      return p;
    case FINGERPRINT_PACKETRECIEVEERR:
      Serial.println("Communication error");
      return p;
    case FINGERPRINT_IMAGEFAIL:
      Serial.println("Imaging error");
      return p;
    default:
      Serial.println("Unknown error");
      return p;
  }

  // OK success!

  p = finger.image2Tz();
  switch (p) {
    case FINGERPRINT_OK:
      Serial.println("Image converted");
      break;
    case FINGERPRINT_IMAGEMESS:
      Serial.println("Image too messy");
      return p;
    case FINGERPRINT_PACKETRECIEVEERR:
      Serial.println("Communication error");
      return p;
    case FINGERPRINT_FEATUREFAIL:
      Serial.println("Could not find fingerprint features");
      return p;
    case FINGERPRINT_INVALIDIMAGE:
      Serial.println("Could not find fingerprint features");
      return p;
    default:
      Serial.println("Unknown error");
      return p;
  }

  // OK converted!
  p = finger.fingerSearch();
  if (p == FINGERPRINT_OK) {
    Serial.println("Found a print match!");
    beep(1,100);
  } else if (p == FINGERPRINT_PACKETRECIEVEERR) {
    Serial.println("Communication error");
    return p;
  } else if (p == FINGERPRINT_NOTFOUND) {
    Serial.println("Did not find a match");
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Vân tay không");
    lcd.setCursor(3,1);
    lcd.print("hợp lệ!");
    beep(2,500);
    delay(1000);
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Vui lòng quét");
    lcd.setCursor(4,1);
    lcd.print("vân tay!");
    return p;
  } else {
    Serial.println("Unknown error");
    return p;
  }

  // found a match!
  int id = finger.fingerID;
  Serial.print("Found ID #"); Serial.print(id);
  Serial.print(" with confidence of "); Serial.println(finger.confidence);
  String json = readFile("/fingerlist.json");
  DynamicJsonDocument doc(200);
  DeserializationError error = deserializeJson(doc, json);
  if (error) {
    Serial.print(F("deserializeJson() failed: "));
    Serial.println(error.f_str());
  }
  JsonObject obj = doc.as<JsonObject>();
  bool hasTime = obj.containsKey(String(id));
  if(hasTime){
    String code = doc[String(id)].as<String>();
    String name = getName(code);
    Serial.println("Name: "+name);
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print(name);
    lcd.setCursor(0,1);
    lcd.print("Đang lưu giờ...!");
    writeLogSheet(code);
  }else{
    Serial.println("Not found name!");
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Vân tay không");
    lcd.setCursor(3,1);
    lcd.print("hợp lệ!");
    delay(2000);
    lcd.clear();
    lcd.setCursor(1,0);
    lcd.print("Vui lòng quét");
    lcd.setCursor(4,1);
    lcd.print("vân tay!");
  }
  return finger.fingerID;
}