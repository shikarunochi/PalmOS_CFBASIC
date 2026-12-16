# CF BASIC - TRGpro用BASICインタプリタ

CFカードのBASICフォルダにある.TXT/.BASファイルを
一覧表示し、選んで実行・表示・編集できます。

## 使い方
1. PCでCFカードにBASICフォルダを作り、プログラムを
   .TXTまたは.BASファイルとして入れます。
   ファイル名はHAT.TXTのような8.3形式が確実です。
   ZIPのBASICフォルダにサンプルが入っています。
2. CFBASIC.prcをCFカードにコピーし、CFproで
   本体メモリへコピーして実行します。
3. ファイル一覧が表示されます。ファイルをタップすると
   RUN / LIST / EDIT / BACK の画面になります。
   RUNで実行、LISTでリスト表示、EDITで編集、
   BACKで一覧へ戻ります。一覧が12本を超える場合は画面下の
   PREV / NEXT、または上下キーでページを送ります。
4. EDITのリスト表示で直したい行をタップすると編集画面に
   なります。Graffitiで入力し、SAVEでCFカードの
   ファイルへ保存します。CANCELで取り消し、
   INS LINEで空行追加、DEL LINEでその行を削除します。
   [KEY]で内蔵キーボード、[JP]でGraffiti日本語入力と
   標準キーボードが使える入力欄が開きます。
   小文字で入力した命令はSAVE時に大文字になります。
   文字列とREMコメントはそのまま保持されます。
5. 実行中に画面をタップすると止まります。
6. 一覧画面下の[DIRECT]で対話モードになります。
   1行入力するとすぐ実行されます。[JP]と[KEY]も
   使えます。[EXIT]で一覧に戻ります。
7. 実行後は画面タップで一覧に戻ります。
   ホームボタンで終了します。実行中もホームボタンで
   中断できます。

BASICフォルダがない場合は、CFカードのルートにある
BASIC.TXTを実行します。

ファイル一覧の「[Run Memo Program]」を選ぶと、
メモ帳の中で1行目がBASIC（またはREM BASIC）のメモを
実行します。CFカードがない機種でも使えます。

## 言語仕様
整数BASICです。小数と文字列変数は使えません。
コロンで区切って1行に複数の文を書けます。
行番号は省略できます。GOTOなどでは行番号が必要です。
命令は小文字でも書けます。編集画面でSAVEすると
命令だけ大文字になります。文字列とREMコメントは
そのまま保持されます。
日本語はプログラムをShift_JISで保存してください。
座標は左上が(0,0)、右下が(159,159)です。
色は0が消去、1が黒、2が灰色、3が反転です。

### 変数と配列
変数はA-Z、A0-Z9です。値は整数です。
```basic
10 A=5
20 B0=A*2
```
DIMで1次元配列を作ります。添字は0からです。
```basic
10 DIM X(9),Y(9)
20 X(0)=100
```

### PRINT
文字列や式の値を表示します。?でも書けます。
;で続けると改行しません。,で空白を入れます。
```basic
10 PRINT "HELLO"
20 PRINT "A=";A
30 ? 2+3*4
```
CHR$(コード)で1バイトの文字を表示します。
```basic
10 PRINT CHR$(65);CHR$(&H42)
```
上の例はABと表示されます。&Hは16進数です。

### LET
変数に値を入れます。LETは省略できます。
```basic
10 LET A=10
20 A=A+1
```

### FOR / NEXT
繰り返しです。STEPで増分を指定できます。
```basic
10 FOR I=1 TO 5
20 PRINT I
30 NEXT I
40 FOR J=10 TO 0 STEP -2
50 PRINT J
60 NEXT J
```

### IF / THEN / ELSE
条件が真ならTHENの後を実行します。
THENの後は行番号か命令を書きます。
```basic
10 IF A>10 THEN PRINT "BIG" ELSE PRINT "SMALL"
20 IF A=0 THEN 100
```

### GOTO
指定した行へ飛びます。
```basic
10 PRINT "LOOP"
20 GOTO 10
```

### GOSUB / RETURN
サブルーチンを呼び、RETURNで戻ります。
```basic
10 GOSUB 100
20 END
100 PRINT "SUB"
110 RETURN
```

### REM
コメントです。行の残りは実行されません。
```basic
10 REM これはコメントです
```

### END / STOP
プログラムを終了します。
```basic
10 END
```

### READ / DATA / RESTORE
DATAの数値を順に読み取ります。
RESTOREで読み取り位置を最初に戻します。
```basic
10 READ A,B
20 PRINT A;",";B
30 RESTORE
40 READ C
50 PRINT C
60 DATA 12,-34
70 END
```
上の例は12, -34と12を表示します。

### CLS
画面を消去します。
```basic
10 CLS
```

### PSET / PRESET
点を描きます。色は省略すると黒です。
PRESETは点を消します。
```basic
10 PSET (80,80)
20 PSET (90,80),2
30 PRESET (80,80)
```

### LINE
直線を描きます。色の後にBで四角形の枠、
BFで塗りつぶした四角形になります。
色を省略する場合は,,Bのように書きます。
```basic
10 LINE (0,0)-(159,159)
20 LINE (20,20)-(60,60),1,B
30 LINE (80,20)-(120,60),2,BF
```

### CIRCLE
円を描きます。中心と半径を指定します。
```basic
10 CIRCLE (80,80),40
20 CIRCLE (80,80),20,2
```

### TEXT
指定した座標に文字列や値を表示します。
```basic
10 TEXT 40,60,"こんにちは"
20 TEXT 10,10,A
```

### PAUSE
指定したミリ秒だけ待ちます。
```basic
10 PAUSE 1000
```

### WAIT
画面をタップするまで待ちます。
```basic
10 WAIT
```

### PLAY
音楽を演奏します。文字列で音を指定します。
```basic
10 PLAY"CDEFGAB>C"
```
音名はCDEFGAB、休符はRです。
#と+で半音上げ、-で半音下げます。
O1-O8でオクターブ、>と<でオクターブを上下します。
T30-T300でテンポ、L1-L64で音の長さを指定します。
音名の後の数字で、その音だけ長さを変えられます。
数字が無い音はLの長さになります。
.で付点、V0-V15で音量です。
```basic
10 PLAY"T120 O4 L4 C4C5C2 R G8."
```

### 演算子
+ - * / MOD ^ が使えます。/は整数の割り算です。
比較は = <> < > <= >= です。真は1、偽は0です。
AND、OR、NOTも使えます。
```basic
10 PRINT 17/5
20 PRINT 17 MOD 5
30 PRINT 2^10
```

### 関数
ABS(絶対値)、SGN(符号)、INT(整数化)、
SQR(平方根)、SIN、COS、RND(乱数)が使えます。
SINとCOSは度を引数として-100から100を返します。
RND(N)は0からN-1の乱数を返します。
```basic
10 PRINT ABS(-5)
20 PRINT SQR(144)
30 PRINT SIN(30)
```

## サンプル
- `BASIC/HELLO.TXT` HELLOを5回表示
- `BASIC/GRAPH.TXT` グラフィックのデモ
- `BASIC/HAT.TXT` メキシカンハット
- `BASIC/MIKU.TXT` 初音ミク（MZ-700プロッタデータ変換）
- `BASIC/JP.TXT` 日本語とCHR$のサンプル
- `BASIC/MUSIC.TXT` PLAY命令のサンプル
- `BASIC.TXT` ルート用メキシカンハット

メキシカンハットは描画に数十秒から1分ほど
かかる場合があります。

実機TRGproで起動・実行・編集・日本語入力を確認済みです。

BASIC/MIKU.TXTは、[ピアプロ・キャラクター・ライセンス](https://piapro.jp/license/pcl/summary)に基づいてクリプトン・フューチャー・メディア株式会社のキャラクター「初音ミク」を描いたものです。このファイルについては、こちらのライセンスに従ってください。
