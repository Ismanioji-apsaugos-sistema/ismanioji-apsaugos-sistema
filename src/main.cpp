#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

WebServer server(80);

const int LED1 = 2;
const int LED2 = 3;

bool led1State = false;
bool led2State = false;

// Wokwi-GUEST is the simulator's virtual WiFi network (no password).
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const int WIFI_CHANNEL = 6; // Speeds up the connection in Wokwi

const char* PARAM_MESSAGE = "message";

void notFound() {
    server.send(404, "text/plain", "Not found");
}

String createHtml() {
    String response = R"(
      <!DOCTYPE html><html>
        <head>
          <title>ESP32 Web Server Demo</title>
          <meta name="viewport" content="width=device-width, initial-scale=1">
          <style>
            html { font-family: sans-serif; text-align: center; }
            body { display: inline-flex; flex-direction: column; }
            h1 { margin-bottom: 1.2em; }
            h2 { margin: 0; }
            div { display: grid; grid-template-columns: 1fr 1fr; grid-template-rows: auto auto; grid-auto-flow: column; grid-gap: 1em; }
            .btn { background-color: #5B5; border: none; color: #fff; padding: 0.5em 1em;
                   font-size: 2em; text-decoration: none }
            .btn.OFF { background-color: #333; }
          </style>
        </head>

        <body>
          <h1>ESP32 Web Server</h1>
          <div>
            <h2>LED 1</h2>
            <a href="?toggle=1" class="btn LED1_TEXT">LED1_TEXT</a>
            <h2>LED 2</h2>
            <a href="?toggle=2" class="btn LED2_TEXT">LED2_TEXT</a>
          </div>
        </body>
      </html>
    )";
    response.replace("LED1_TEXT", led1State ? "ON" : "OFF");
    response.replace("LED2_TEXT", led2State ? "ON" : "OFF");
    return response;
}

void setup() {
    Serial.begin(115200);
    pinMode(LED1, OUTPUT);
    pinMode(LED2, OUTPUT);

    Serial.print("Connecting to WiFi... ");
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password, WIFI_CHANNEL);
    if (WiFi.waitForConnectResult() != WL_CONNECTED) {
        Serial.printf("WiFi Failed!\n");
        return;
    }
    Serial.println(" Connected!");

    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

    server.on("/", HTTP_GET, [](){
        if (server.hasArg("toggle")) {
            String toggle = server.arg("toggle");
            Serial.print("Toggle LED #");
            Serial.println(toggle);

            switch (toggle.toInt()) {
                case 1:
                    led1State = !led1State;
                    digitalWrite(LED1, led1State);
                    break;

                case 2:
                    led2State = !led2State;
                    digitalWrite(LED2, led2State);
                    break;
            }
        }

        server.send(200, "text/html", createHtml());
    });

    server.on("/get", HTTP_GET, []() {
        String message = server.hasArg(PARAM_MESSAGE)
            ? server.arg(PARAM_MESSAGE)
            : "No message sent";
        server.send(200, "text/plain", "Hello, GET: " + message);
    });

    server.on("/post", HTTP_POST, [](){
        String message = server.hasArg(PARAM_MESSAGE)
            ? server.arg(PARAM_MESSAGE)
            : "No message sent";
        server.send(200, "text/plain", "Hello, POST: " + message);
    });

    server.onNotFound(notFound);

    server.begin();

    Serial.println("HTTP server started (http://localhost:8180)");
}

void loop() {
    server.handleClient();
    delay(10); // Speeds up the simulation in Wokwi
}
