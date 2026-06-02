import serial
import time
import requests

#config
SERIAL_PORT = 'COM9'        # serial port
BAUD_RATE = 9600
WRITE_API_KEY = "LNWH2VLWAR3T4XAT"
BASE_URL = "https://api.thingspeak.com/update"


try:
    print(f"Attempting to connect to {SERIAL_PORT}...")
    ser = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=1)
    time.sleep(2) # wait for connection to settle
    print("Connected! Starting upload loop...")

    while True:
        # clear buffer
        ser.reset_input_buffer()
        
        line = ser.readline().decode('utf-8').strip()
        
        if line:
            try:
                parts = line.split(',')
                if len(parts) == 2:
                    temp = parts[0]
                    hum = parts[1]
                    
                    # prepare and Send
                    payload = {'api_key': WRITE_API_KEY, 'field1': temp, 'field2': hum}
                    response = requests.get(BASE_URL, params=payload)
                    
                    if response.status_code == 200:
                        print(f" [SUCCESS] Uploaded Fresh Data: Temp={temp}C, Hum={hum}%")
                    else:
                        print(f" [ERROR] Server replied: {response.status_code}")
                    
                    # thingspeak free tier 15s delay
                    time.sleep(15) 
            except ValueError:
                print("Data Error (Ignored)")
        else:
            # if we flushed the buffer and didn't get data immediately, 
            # we loop back and try again.
            time.sleep(1)

except serial.SerialException:
    print(f"Error: Could not open {SERIAL_PORT}. Is Arduino plugged in?")
except KeyboardInterrupt:
    print("\nStopped by user.")