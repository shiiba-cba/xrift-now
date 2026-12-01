# XRift Now

XRift NowはXRiftの非公式プロジェクトです。

XRiftに今何人いて、どのフレンドがオンラインかを手元で確認する卓上端末です。M5Stack CoreS3 SEを使い、USB給電と2.4 GHz Wi-Fiで動作します。待機中は日本時間の時計として使えます。

3Dプリント用のケースは、配線をカバー内に収める「カバー付きケース」と、設置面積を抑えた「コンパクトベース」の2種類です。

**カバー付きケース**

![カバー付きケースで動作中のXRift Now](assets/photos/covered-case-front.jpg)

**コンパクトベース**

![コンパクトベースで動作中のXRift Now](assets/photos/compact-base-front.jpg)

## 必要なもの

まず本体・ユニット・ケーブルを揃えます。ケースを作る場合は、選んだタイプに合わせて、下の部品も用意してください。

### 本体・ユニット・ケーブル

![CoreS3 SE、ByteButton、Encoder、Groveケーブル、USB-Cケーブル](assets/photos/hardware.png)

| 部品 | 必要数 | 用途 | 購入先 | 備考 |
| --- | ---: | --- | --- | --- |
| M5Stack CoreS3 SE（K128-SE） | 1台 | 本体 | [スイッチサイエンス](https://www.switch-science.com/products/9690) · [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6CFC) | — |
| M5Stack Unit ByteButton（U192） | 1台 | 画面切り替え | [スイッチサイエンス](https://www.switch-science.com/products/10111) · [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6N5B) | 20 cmのGrove互換ケーブル1本付属 |
| M5Stack Unit Encoder（U135） | 1台 | 音量・輝度の調整 | [スイッチサイエンス](https://www.switch-science.com/products/7987) · [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6URA) | 20 cmのGrove互換ケーブル1本付属 |
| Grove互換ケーブル（4ピン・10 cm） | 2本 | Grove配線 | [スイッチサイエンス](https://www.switch-science.com/products/5213) · [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-5CLV) | カバー付きケースに必要。コンパクトベースまたはケースなしの場合は、ユニット付属の20 cmケーブルも使用可（リンク先は5本入り） |
| USB-Cデータケーブル | 1本 | 給電・書き込み・設定 | [Amazon（USB-A ↔ USB-C）](https://www.amazon.co.jp/dp/B0CWGT3HWX) · [Amazon（USB-C ↔ USB-C）](https://www.amazon.co.jp/dp/B093L6298K) | 購入例 |

### カバー付きケース用の部品

| 部品 | 必要数 | 用途 | 購入先 | 備考 |
| --- | ---: | --- | --- | --- |
| タッピングねじ（径3 × 8 mm） | 4本 | ベースとカバーの四隅 | [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6DGP) | — |
| M3 × 10 mm 低頭ねじ | 2本 | CoreS3 SEの上押さえ | [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6DDK) | — |
| M3 × 12 mm 低頭ねじ | 4本 | ByteButtonとEncoderに各2本 | [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6DAZ) | — |
| M3六角ナット（1種） | 6個 | 上押さえ、ByteButton、Encoderに各2個 | [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6EBP) | — |
| 貼り付け式クッションゴム | 4個 | ケース底面のすべり止め | [Amazon（使用例）](https://www.amazon.co.jp/dp/B00V5MQQ5A) | 任意 |

### コンパクトベース用の部品

| 部品 | 必要数 | 用途 | 購入先 | 備考 |
| --- | ---: | --- | --- | --- |
| M3 × 12 mm 低頭ねじ | 4本 | ByteButtonとEncoderに各2本 | [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6DAZ) | — |
| M3六角ナット（1種） | 4個 | ByteButtonとEncoderに各2個 | [千石電商](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6EBP) | — |
| 貼り付け式クッションゴム | 4個 | ケース底面のすべり止め | [Amazon（使用例）](https://www.amazon.co.jp/dp/B00V5MQQ5A) | 任意 |

USB-Cデータケーブルは、給電元（PCやUSB電源アダプター）の端子に合わせて、USB-A ↔ USB-CまたはUSB-C ↔ USB-Cを選びます。設置場所から給電元までの距離とケーブルの取り回しに合わせて、適切な長さを選んでください。

表の数量は1台分です。カバー付きケースまたはコンパクトベースを作る場合は、3Dプリンターが必要です。

このほかに、2.4 GHzのWPA2 Wi-Fiが必要です。

カバー用のねじ頭は径5.6 mm、高さ2 mmが目安です。ねじ頭が座ぐりに収まり、ユニット固定ねじがカバーに干渉しないことを組み立て時に確認してください。ナットの設計寸法は対辺5.5 mm、厚さ2.4 mmです。

## 配線

USBケーブルを抜いてから、**CoreS3 SEのPort A → ByteButton → Encoder** の順にGroveケーブルを接続します。

![左のGroveケーブルでCoreS3 SEとByteButtonを、右のケーブルでByteButtonとEncoderを接続した状態](assets/photos/grove-wiring.png)

## ビルドと書き込み

PlatformIOをセットアップし、このREADMEがあるディレクトリで実行します。Windows PowerShellの例です。

```powershell
$pio = "$env:USERPROFILE/.platformio/penv/Scripts/platformio.exe"
& $pio run -e cores3se_live
& $pio device list
```

USB接続前後で増えたポートを確認し、以下の `COM3` を実機に合わせて変更します。

```powershell
$port = "COM3"
& $pio run -e cores3se_live -t upload --upload-port $port
```

書き込み後にUSBが再列挙された場合はポートを確認し直します。起動ログは必要に応じて `& $pio device monitor --port $port --baud 115200` で確認できます。セットアップコマンドを実行する前に、起動ログを表示しているPlatformIOのシリアルモニターを `Ctrl+C` で終了し、COMポートを空けてください。

## Wi-FiとXRift APIキーの設定

XRift Nowが参加人数、ワールド名、オンラインのフレンドを取得できるように、XRiftでAPIキーを作成します。

1. XRiftの「設定」を開き、APIキー欄の「新規作成」を押します。
2. 開いたダイアログのキー名欄に、用途が分かる任意の名前（例「XRift Now」）を入力し、`read:instances`、`read:worlds`、`read:friends` の3つのスコープを選択します。
3. 「作成」を押し、発行されたAPIキーをコピーします。

各スコープの詳細は[XRift Public APIのドキュメント](https://docs.xrift.net/public-api/v1)を参照してください。

CoreS3 SEをUSBでPCにつなぎ、PowerShellで以下のコマンドを実行します。`COM3` は「ビルドと書き込み」で確認したポートに置き換えてください。このコマンドでWi-Fi情報と作成したAPIキーを実機に設定します。

```powershell
$py = "$env:USERPROFILE/.platformio/penv/Scripts/python.exe"
$port = "COM3"
& $py tools/provision_probe.py $port --instances --remember
```

SSID、Wi-Fiパスワード、APIキーを順に入力します。パスワードとキーは入力時に表示されません。最初のAPI取得が成功し、`Credentials saved (NVS)` と表示されれば、設定は実機に保存されています。ログの表示を終えるには Ctrl+C を押します。

一度保存すれば、次回からはUSB-Cケーブルを抜き差しして給電するだけで起動し、保存済みのSSID、Wi-Fiパスワード、APIキーを使って自動接続します。普段の使用時は、USB-Cで給電できればPCとのデータ通信は不要です。USB電源アダプターでも使えます。

- 一時的な接続には `--remember` を外します。再起動すると、保存済み設定があればそちらに戻ります。
- 保存済み設定を解除するには `& $py tools/provision_probe.py $port --forget` を実行し、`Credentials cleared` を確認します。NVSは暗号化しておらず、この操作はフラッシュ上の旧データの物理消去を保証しません。資格情報を含むフラッシュバックアップはローカルで管理してください。

## 画面と操作

| 0番：オンラインフレンド | 1〜7番：インスタンスの詳細 |
| --- | --- |
| ![オンラインフレンドの人数、一覧、プロフィール画像の枠、全体の参加状況](assets/screens/friends.png) | ![ワールド名、参加人数と定員、参加者一覧、QRコード](assets/screens/instance.png) |

画面は架空のユーザー名とワールド名を使った表示例です。QRコードもサンプルです。

| 操作 | 表示・動作 |
| --- | --- |
| Byteボタンの0 | オンラインフレンドの人数を大きく表示し、その下にフレンド一覧を表示します。右上に全体の参加人数、稼働中のインスタンス数、参加人数の推移をまとめます。プロフィール画像が取得できる場合は右側に表示します。 |
| Byteボタンの1〜7 | 参加者がいるインスタンスを人数順に表示します。ワールド名、参加人数・定員、取得できた参加者名、インスタンスを開くQRコードを表示します。インスタンスの割り当ては取得ごとに更新します。 |
| ノブを押す | 音量と液晶の明るさを切り替えます。 |
| ノブを回す | 選択中の項目を調整します。音量0%で消音、液晶の明るさは10〜100%です。 |

通常画面の上段に日本時間、下段に次回更新が近づくにつれて満ちるゲージを表示します。データは取得完了からおおむね60秒間隔で更新します。フレンド一覧は最大24人を5人ずつ表示し、表示対象を5秒ごとに切り替えます。

続けて取得に成功した結果で、前回の一覧にいなかったフレンドが**今回のオンライン一覧に1人でも加わった**ときに、約1.16秒のドアベル音が更新ごとに1回鳴ります。オンライン人数が同じでも、メンバーの入れ替わりで新しいフレンドが加われば通知します。起動直後や取得失敗・通信断から復帰した後の最初のフレンド取得は基準値になります。 [通知音のWAV](assets/arrival_spring_bell.wav)

### 通知音を鳴らさない時間帯

毎日、日本時間で通知音を止める時間帯を設定できます。初期状態では時間帯による消音は無効です。以下は午前0時から午前6時まで消音する例です。実機をUSBで接続し、「Wi-FiとXRift APIキーの設定」と同じ `$py` と `$port` を使います。

```powershell
& $py tools/provision_probe.py $port --quiet-hours 00:00-06:00
```

開始時刻から消音し、終了時刻から通常どおり通知します。`23:00-06:00` のように日付をまたぐ指定もできます。消音中に新しいフレンドがオンラインになっても、終了後にその通知音は鳴りません。

`Quiet hours saved` と表示されれば、設定は再起動後も有効です。解除するには `--quiet-hours off` を指定します。

## 待機時計

約10分無操作で減光し、日本時間の時計、参加人数、オンラインフレンドの情報を表示します。焼き付き対策として表示位置を約2分ごとに移動します。画面タップやノブ操作で復帰し、Byteボタンを押すと対応する画面を表示します。

![待機時計の表示例。日本時間、参加人数、オンラインフレンドの人数と架空のフレンド名を表示](assets/screens/standby-clock.png)

`& $py tools/provision_probe.py $port --standby on` の末尾でモードを指定できます。

| モード | 動作 |
| --- | --- |
| `on`（既定） | 減光した時計を表示し続けます。 |
| `sleep` | 減光のあと、最後の操作から約30分で消灯します。 |
| `off` | 待機画面を無効にします。 |

減光中・消灯中もデータ取得、LED、通知音は動作します。

## 3Dプリント用ケース

USB-Cケーブルを外して作業します。以下の左右は、CoreS3 SEの画面を正面から見た向きです。

### カバー付きケース

![カバー付きケースに組み込んだXRift Nowの動作中の様子](assets/photos/covered-case-in-use.jpg)

| 項目 | 内容 |
| --- | --- |
| 外寸 | 126 × 88 mm |
| 構成 | ベース、カバー、CoreS3 SEの上押さえ。Grove配線の大部分はカバー内に収まります。 |
| データ | [FreeCADモデル](cad/covered-case/XRift-Covered-Case.FCStd) · [印刷用STL一式](cad/covered-case) |
| 印刷 | `XRift-Covered-Case-Cover.stl` と `XRift-Covered-Case-Logo-White.stl` を同時に読み込み、1つのオブジェクトの複数パーツとして取り込みます。単色は同じフィラメント、多色は黒と白を割り当てます。多色では第1層でロゴの細線を確認します。 |

#### カバー付きケースの組み立て

![手順3の配線例。カバーを載せる前にByteButtonとEncoderをつなぎ、CoreS3 SE側のケーブルを出しておく](assets/photos/covered-case-internal-wiring.png)

![カバーの開口にCoreS3 SE用のGroveケーブルを通した状態](assets/photos/covered-case.png)

| 手順 | 作業 |
| ---: | --- |
| 1 | **ベースと固定部品を準備する。** 印刷したベース・カバー・上押さえを用意します。ベース底面の六角のくぼみにM3ナットを6個入れます。ByteButton、Encoder、上押さえに各2個使います。 |
| 2 | **ByteButtonとEncoderを固定する。** ByteButtonをベース手前の位置決め突起の間に置き、対角の2穴をM3 × 12 mmねじで固定します。EncoderはGrove端子が奥を向くように置き、同じ長さのねじ2本で固定します。 |
| 3 | **Groveケーブル2本を配線する。** ByteButton右端とEncoderを10 cmケーブルでつなぎ、配線をカバー内に収めます。もう1本の10 cmケーブルはByteButton左端につなぎ、CoreS3 SE側の端をCoreS3 SE左脇のGrove開口から外へ出しておきます。カバーをかぶせる前に、ケーブルがねじ穴や位置決めピンにかかっていないことを確認します。 |
| 4 | **カバーを固定する。** 2本の支持柱とEncoderのノブをそれぞれの開口に通し、位置決めピンを合わせてカバーをベースに載せます。ケーブルの挟み込みがないことを確認し、ベース底面の四隅から3 × 8 mmのタッピングねじで固定します。 |
| 5 | **CoreS3 SEを取り付ける。** 本体の下端を2本の支持柱の受けに載せます。背面から上押さえを取り付け、爪を本体の上縁に掛けてM3 × 10 mmねじ2本で固定します。左脇の開口から出しておいたGroveケーブルをCoreS3 SEのPort Aに差します。 |
| 6 | **クッションゴムを貼る（任意）。** ベース底面の四隅付近の平らな面に、ねじやナットの位置を避けて、貼り付け式クッションゴムを1個ずつ貼ります。 |
| 7 | **動作を確認する。** ねじ頭やねじ先が底面から突き出ていないこと、ByteButtonを押せること、Encoderのノブを回して押し込めることを確かめます。USB-Cで給電し、画面の起動と各操作を確認します。 |

### コンパクトベース

![コンパクトベースに組み込んだXRift Nowの動作中の様子](assets/photos/compact-base-in-use.jpg)

![コンパクトベースにByteButtonとEncoderを固定した状態。CoreS3 SEは左側の受けに差し込む](assets/photos/compact-base.png)

| 項目 | 内容 |
| --- | --- |
| ベースの外寸 | 94 × 68 mm。張り出すユニットやケーブルの寸法は別途見込んでください。 |
| 構成 | カバーなしの一体型ベース。CoreS3 SEは65°の受けに差し込み、ByteButtonとEncoderはベースに直接ねじ止めします。 |
| データ | [FreeCADモデル](cad/compact-base/XRift-Compact-Base.FCStd) · [印刷用STL](cad/compact-base/XRift-Compact-Base.stl) |
| 印刷 | 平らな底面をベッド側に置きます。 |

#### コンパクトベースの組み立て

| 手順 | 作業 |
| ---: | --- |
| 1 | **固定部品を準備する。** ベース底面の六角のくぼみにM3ナットを4個入れます。 |
| 2 | **ByteButtonとEncoderを固定する。** ByteButtonは対角の2穴、EncoderはGrove端子が奥を向くように置いて2穴を使い、それぞれM3 × 12 mmねじで固定します。 |
| 3 | **CoreS3 SEを載せて配線する。** 本体を受けの傾きに沿って斜め上から差し込みます。CoreS3 SEのPort AをByteButton左端に、ByteButton右端をEncoderにつなぎます。Groveケーブルは端子を引っ張らないようベースの外へ逃がします。 |
| 4 | **クッションゴムを貼る（任意）。** ベース底面の四隅付近の平らな面に、ねじやナットの位置を避けて、貼り付け式クッションゴムを1個ずつ貼ります。 |
| 5 | **動作を確認する。** ねじ先の突出や操作時のぐらつきがないことを確認し、USB-Cで給電します。移動するときは、ケーブルを外し、CoreS3 SEを斜め上に抜いてから運びます。 |

## ライセンス

- 自作のファームウェア、ツール、設定、ドキュメント、通知音は [MIT License](LICENSE) で公開します。
- 自作のケース設計（FreeCADモデルとSTL）は [CC BY 4.0](cad/LICENSE) で公開します。クレジットは「XRift Now Case Design © 2026 shiiba」としてください。
- XRift公式Discordにて、XRift開発者のsawa-zen氏から、公式ロゴを組み込んだ3Dプリント用ファイルの公開について許可をいただいています。公式ロゴ自体には、本プロジェクトのMITおよびCC BY 4.0ライセンスは適用されません。
- 同梱する第三者素材にはそれぞれの条件が適用されます。[Noto Sans JP](assets/NotoSansJP-OFL.txt)、[stb_image](src/vendor/stb_image.h)、[CA証明書バンドル](assets/icon_roots_LICENSE.txt)、[GTS Root R4の出典](src/xrift_probe_ca.h)を参照してください。
