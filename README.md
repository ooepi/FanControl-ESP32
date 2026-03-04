# Fan controller ESP32
- This is the ESP32 part of the Fan Control System for my DIY Laptop Cooler
- It should work out of the box, you just need to insert into the main cpp file your
    - Wifi name
    - Wifi password
- I have used an ESP32 C3 Supermini microcontroller, and the pins i used were
    - 0: Fan PWM
    - 7: Encoder PinA
    - 8: Encoder PinB
    - 10: Encoder Switch (push button)
- The controller has 2 modes, automatic, and manual
    - You can switch between these modes by clicking the rotary encoder once
    - In automatic mode, the system waits for fan speed data from the desktop application (or any other service you want)
        - It is setup as a simple server, and expects just an integer between 0 and 100 to set the fan speed to that. I will provide the HTTP requests specs below
    - In Manual mode, the fan speed can be adjusted manually with the rotary encoder, between 0 and 100, in increments of 2.
- When holding the rotary encoder pushed down for a few seconds, you enter a menu, where you can see the local IP address <ESP_IP_ADDRESS> that is created, and this is the address you need to send the requests to.
    - In the same menu, you can also go into standby mode, where the fans and the screen will be turned off. You can exit the standby mode by clicking the rotary encoder again.

---
## HTTP Request Specification

### 1. Set fan speed
To send fan speed data to the controller, the computer software must make an HTTP POST request.

- **Endpoint**: http://<ESP_IP_ADDRESS>/fanspeed
- **Method**: POST
- **Content-Type**: application/x-www-form-urlencoded
- **Parameter Name**: speed
- **Value**: An integer between 0 and 100 (representing percentage).

**Response Codes**
- **200 OK**: Data received and speed updated successfully.
- **400 Bad Request**: Missing parameters or value is out of range (must be 0-100).

#### Examples

**1. cURL (command line)**

```curl -X POST -d "speed=75" http://192.168.1.100/fanspeed```

**2. Python**
```python
import requests

url = "http://192.168.1.100/fanspeed"
data = {"speed": 75}

try:
    response = requests.post(url, data=data)
    if response.status_code == 200:
        print("Success")
    else:
        print(f"Error: {response.text}")
except Exception as e:
    print(f"Connection failed: {e}")
```

**3. C#**
```csharp
using System.Net.Http;
using System.Collections.Generic;

using (var client = new HttpClient())
{
    var values = new Dictionary<string, string>
    {
        { "speed", "75" }
    };

    var content = new FormUrlEncodedContent(values);
    var response = await client.PostAsync("http://192.168.1.100/fanspeed", content);
}
```

---

### 2. Send Temperature Data
To display the CPU and GPU temperatures on the OLED screen.

- **Endpoint**: http://<ESP_IP_ADDRESS>/temp
- **Method**: POST
- **Content-Type**: application/x-www-form-urlencoded
- **Parameters**:
    - cpu: Float value (e.g., "65.5")
    - gpu: Float value (e.g., "70.2")

**Example (cURL):**

```curl -X POST -d "cpu=65.5&gpu=70.2" http://192.168.1.100/temp```

---
### 3. Get Device Status
Retrieve diagnostics about current mode, temperatures, and uptime.

- **Endpoint**: http://<ESP_IP_ADDRESS>/status
- **Method**: GET
- **Example Response**:
```
Status: OK
Mode: Auto
CPU Temp: 65.50°C
GPU Temp: 70.20°C
Fan Speed: 75%
Free Heap: 156000 bytes
Uptime: 120 seconds
```