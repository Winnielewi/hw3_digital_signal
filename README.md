# hw3_digital_signal
UP_DOWN_SCALE

EXE的內容是 使用多相採樣去達成的 up downscale 

指令 xxx.exe input.wav target_fs output.wav 

xxx.exe = 該exe檔案的路徑

input.wav = wav檔案的路徑

target_fs = 想要達成的fs 

output.wav = 輸出wav檔案的路徑

//------------------------------

如果直接對著EXE點兩下會爆炸 

並不會

他會對同一個資料夾中 名字是"input.wav" 的檔案做up-downscale

f_sample = 8KHZ 

輸出到同個資料夾中 名字是"output.wav"

//-------------------------------

source code 如DSP_HW3.cpp

code 中有三個部分 有照著課本的去做的 但是會非常非常久 甚至會爆記憶體

所以我沒有把他編譯到EXE中 老師有興趣可以去開起來重新編譯玩玩看

這個EXE是完整版 沒有相依的DLL等等 所有吃得下EXE的電腦都可以用

<img width="888" height="541" alt="image" src="https://github.com/user-attachments/assets/61a0d2ab-4e7f-469b-9010-14ddde9580aa" />

第三種做法是老師您下課跟我討論的一種算法 可以只算其中的一部分

Chatgpt 有證明給我看了 但是似懂非懂

somehow it works :D

Python部分之後補上


