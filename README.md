# hw3_digital_signal
UP_DOWN_SCALE

EXE的內容是 使用多相採樣去達成的 up downscale 

指令 xxx.exe input.wav target_fs output.wav 

xxx.exe = 該exe檔案的路徑

input.wav = wav檔案的路徑

target_fs = 想要達成的fs 

output.wav = 輸出wav檔案的路徑



如果直接對著EXE點兩下會爆炸 

並不會

他會對同一個資料夾中 名字是"input.wav" 的檔案做up-downscale

輸出到同個資料夾中 名字是"output.wav"



source code 如DSP_HW3.cpp


