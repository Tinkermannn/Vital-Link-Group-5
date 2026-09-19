#define REED_PIN 27

void setup()
{
    Serial.begin(115200);

    pinMode(REED_PIN, INPUT);

    Serial.println("Magnetic Reed Switch Test");
    Serial.println("-------------------------");
}

void loop()
{
    int state = digitalRead(REED_PIN);

    if (state == HIGH)
    {
        Serial.println("MAGNET NOT DETECTED");
    }
    else
    {
        Serial.println("MAGNET DETECTED");
    }

    delay(500);
}