# CoffeePID

An ESP8266 / Arduino based "PID" controller for your coffee machine controlled via a web interface. 

![CoffeePID Homescreen](images/CoffeePID_Homescreen.png)

Besides a really precise temperature control CoffeePID adds software based overheating protection and a standby mode. The standby is activated 30 minutes after power on, the homescreen shows the remaining time. In standby you can wake up the machine with a button on the homescreen, which restarts the 30 minutes.

## Features

| Homescreen | Standby and wake up | Steam mode |
|---|---|---|
| <img src="images/CoffeePID_home.png" alt="Homescreen with the temperature, the steam button and the time until standby" width="260"> | <img src="images/CoffeePID_standby.png" alt="Homescreen in standby with the wake up button" width="260"> | <img src="images/CoffeePID_steam.png" alt="Homescreen in steam mode with target temperature and remaining time" width="260"> |
| Temperature, heater state (red dot while heating) and the time until standby | After 30 minutes the heater is switched off, one tap wakes the machine up again | Raises the target for up to 5 minutes, see [Steam mode](#steam-mode) |

| Temperature chart | Settings |
|---|---|
| <img src="images/CoffeePID_chart.png" alt="Temperature chart of a brew with the heater state below" width="260"> | <img src="images/CoffeePID_settings.png" alt="Settings with the brewing and the steam temperature" width="260"> |
| The last 10 minutes with the heater state and a CSV export, here a heat up from 58 °C. See [Temperature chart](#temperature-chart) | Brewing and steam temperature, wifi |

Further features without a screen of their own:

- [temperature control](#temperature-control) with a model of the boiler, described in detail in [docs/temperature-control.md](docs/temperature-control.md)
- the heater is locked when temperature readings stay away or the temperature gets too high
- [updates via wifi](#using-the-command-line)

## Overview

There are already a lot of similar projects out there, but the main difference(s) of CoffeePID are:
- the PT1000 thermo element to measure the temperature (more precise than a type k thermocouple)
- the complete invisi- and reversible build, controlled by a web interface

I wrote a whole blog series about this project. If you want to learn more about the details regarding components and software, you may want to take a look:
- [project idea and hardware choice](https://1024kilobyte.com/blog/2020/3/3/new-project-coffeepid-a-generic-pid-controller-for-coffee-machines)
- [writing the arduino code](https://1024kilobyte.com/blog/2020/3/3/coffeepid-the-software)
- [creating the web interface](https://1024kilobyte.com/blog/2020/8/2/coffeepid-the-web-interface)
- [putting everything together](https://1024kilobyte.com/blog/2020/7/22/coffeepid-the-build)
- optimizing the project (work in progress)

## Hardware Setup

The project contains of 4 main components
- an ESP8266 microcontroller board (with minor modifications other boards will work also)
- a MAX31865 breakout board with a PT1000 thermo element
- a SSR-25DA relay (pin variable "relayPin" in code)
- a 3,3 V power supply

The MAX31865 is connected via SPI to the ESP8266, the pinout is defined in the header of the arduino file. You can also set the relay pin there.

## Wiring

To integrate CoffeePID you only need 230V for the power supply and replace the thermostat with the SSR. The wiring and placement of the project inside my Gaggia Classic is described in this [blog post](https://1024kilobyte.com/blog/2020/7/22/coffeepid-the-build). If you have a different coffee machine, you will have to adapt the wiring to your make and model. But I hope reading about my journey may help you to do this.

# Setup / Install

As the project is based on the Arduino environment, you need to install some prerequisites to use this project. Those are:

- Arduino IDE
- ESP8266-extension to the Arduino IDE
- LittleFS-extension to the Arduino IDE

You should then be able to checkout this project and open the "CoffeePID.ino"-file in your Arduino IDE. Then if a compatible ESP8266-board is connected, you should be able to transfer the data-folder to the LittleFS area (Tools-menu: ESP8266 LittleFS Data Upload). And finally you just have to transfer the sketch to the ESP via the upload button in the Arduino IDE. If the configured wifi can't be reached within 20 seconds after power on, CoffeePID starts its own wifi until the next restart. On first startup the CoffeePID is starting its own wifi called "CoffeePID", the password is "coffeepid", you may take a look at the serial monitor to check for any issues. After connecting to this network the ESP can be reached via the url [http://coffeepid.local](http://coffeepid.local). You can change the wifi settings in the settings tab of the website.

To simplify the usage I created two QR codes you can use to connect to the CoffeePID wifi and then visit its homepage. You can print them and place them somewhere close to your coffee machine for even quicker access to CoffeePID. If you change the accesspoint settings you obviously have to create your own QR code to connect.

## QR Code to connect to the Wifi

![WiFi Accespoint credentials](images/CoffeePID_wifi_ap_qr_code.png)

## QR Code to open the CoffeePID frontend

![http://coffeepid.local](images/CoffeePID_frontend_qr_code.png)

## Temperature control

The sensor sits on the outside of the boiler and overstates every heater pulse: one second of full power shows as +1.7 °C after 17 seconds, of which only +0.6 °C stay. A controller that only looks at the sensor value therefore keeps swinging. So CoffeePID runs a small model of the boiler along with the real one, corrects it with every reading (an observer) and calculates the heater power from the estimated state of heater, sensor position and water (see "heatercontrol.h" for the model and the parameters, they were fitted to recordings of a Gaggia Classic). The relay is switched in short pulses, so the heater delivers the calculated power. Far below the target the heater just runs at full power. How this controller was chosen, with the measurements and the comparison to other controllers, is described in [docs/temperature-control.md](docs/temperature-control.md).

## Steam mode

The steam button on the homescreen raises the target to the steam temperature (see settings) for up to 5 minutes, with the heater at full power below it. Leave the steam switch of the machine off for this, as the switch bypasses the relay of CoffeePID. The steam thermostat of the machine stays in the circuit, so the steam temperature has to be below its switching point - use the temperature chart while steaming with the switch of the machine to find it.

## Temperature chart

The chart icon in the header opens a chart of the boiler temperature, the target temperature and the heater state. CoffeePID records a sample every 250 ms and keeps the last 10 minutes, the browser keeps up to 30 minutes while the page is open. You can pause the chart to read single values and download the recorded data as a csv file (also available at [http://coffeepid.local/history.csv](http://coffeepid.local/history.csv)).

Be aware that the sensor measures the temperature of the boiler and not the temperature of the water at the coffee puck.

## Using the command line

If you prefer the command line, you can use the script "flash.sh" instead of the Arduino IDE (tested on macOS). It needs [arduino-cli](https://arduino.github.io/arduino-cli/) with the esp8266 platform and the libraries "Adafruit MAX31865 library" and "ArduinoJson" (version 6). The script compiles the sketch and transfers it together with the data-folder to a WEMOS D1 mini pro connected via USB. With "./flash.sh --backup" you can save the whole flash of the device to a file before.

After the first transfer via USB you can update the CoffeePID via wifi with "./flash.sh --wifi" (or "./flash.sh --wifi 192.168.4.1" if the name can't be resolved). This replaces the sketch and the files of the web interface, the settings on the device stay untouched. The machine goes into standby during the update and restarts afterwards. Updates via wifi are protected by a password: the script creates the file "ota_password.h" with a random password on its first run and compiles it into the sketch. This file is not part of the repository, keep it - without it you have to use USB again. If you compile with the Arduino IDE and want updates via wifi, create this file yourself with the line `#define OTA_PASSWORD "your password"`.

Disconnect the internal power supply of the CoffeePID from mains before you connect the USB cable! Be aware that the data-folder contains the "config.json", so the wifi settings and the target temperature of the device are reset.

# Development

As the webserver is optimized to only deliver *.gz-compressed files you have to re-compress any file after you changed it. To make this more convenient I added a shell-script to the root of the project called "optimize.sh". It should work without any changes on Mac and Linux systems, as long as you have the used tools installed, like purgecss and uglifycss. Before executing the script you need to unpack the "app.html.gz" to "app.html" inside the "www"-folder and the "content.js.gz" to "content.js" inside the "js"-folder.

The browser caches all files except the "app.html" for a year. If you change a css- or js-file, increase the version in its link inside the "app.html" (e.g. "js/app.min.js?v=3"), else the clients keep using the old file.