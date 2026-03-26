#!/bin/bash
#dynamic link
sudo rm -f /usr/lib/libmsc.so /usr/lib/libw_ivw.so
sudo rm -f /usr/local/lib/libmsc.so /usr/local/lib/libw_ivw.so
sudo cp ../libs/x64/* /usr/lib
sudo ldconfig
sudo cp ../libs/x64/* /usr/local/lib
sudo ldconfig

# path=${pwd}
# sed 's/appid = \w{8}/appid = $1/' ../src
# sed 's//home//gcz//test\//${path}' ../src
