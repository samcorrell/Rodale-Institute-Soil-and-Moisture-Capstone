# Rodale-Institute-Soil-and-Moisture-Capstone
This contains the Wisblock RAK .ino files for the two microcontrollers in charge of sending and receiving data from the soil moisture and temperature sensor. In the scripts file is a python script for transferring the base node data to a csv file.

Dependencies: 
- pyserial
To download, run pip3 install pyserial or install using whatever python dependency installer you use (dependency is only around 90kB)

To run the script: 
- Specify the port name you are using in the code under the PORT variable. Leave it as "none" if you are using a mac to automatically find the port.
- run using command python3 base_logger.py in the correct folder to run the script
- readings come in once every hour, so leave script running for a long period of time to collect multiple readings
- when finished collecting, exit script with control+C and readings will be saved in a csv file in the same folder as the script

I recommend leaving the base microcontroller unplugged and plugging in for a week or 2 weeks when you actually want to collect the data.
