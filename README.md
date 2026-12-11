# ReviMeter

Pass-through loudness and peak meter by keiso, for use on a track
insert in the DAW. The audio is never modified (bit-transparent,
zero latency); the plugin only measures.

Measured values (ITU-R BS.1770 K-weighting, coefficients computed
per sample rate, 44.1 kHz to 192 kHz):

- Integrated LUFS (gated: absolute gate -70 LUFS, relative gate
  -10 LU), Momentary (400 ms) and Short-term (3 s) LUFS
- LRA (EBU Tech 3342 method) and Short-term percentiles
  P10 / P50 / P90 / P95 from a 0.1 LU histogram
- Sample Peak per channel and True Peak (4x polyphase
  oversampling, measurement branch only), with an over indicator
  above -1.0 dBTP
- PLR (True Peak minus Integrated) and a display-only delta to a
  Target LUFS (-30 to -6, default -14). The target never affects
  the audio.

Workflow: press **Learn**, play the track once, stop. With
Transport Follow on (default) the measurement accumulates only
while the host plays and freezes when it stops. Results are
stored in the DAW project, so a learned pass survives save/load.
A value is only shown for Integrated once at least 3 seconds of
audio above the absolute gate have been measured.

Note: on a single track these figures describe that track alone.
They are for gain staging and for the planned "learn, then set
initial dynamics settings" stage 2 - they are not a master-bus
delivery loudness measurement.

There are deliberately no presets or A/B comparison: a meter has
no sonic settings to store (approved exception, SPEC section 8).

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.0.0 source implemented and Linux-checked locally
(all DSP tests in SPEC section 10 pass; see PROGRESS.md).
The Mac build has NOT been run yet; it starts on a separate
instruction. See SPEC.md and PROGRESS.md.

## インストール（Macビルド後）

| ファイル | コピー先 |
|---|---|
| `ReviMeter.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `ReviMeter.component` | `~/Library/Audio/Plug-Ins/Components/` |

すでに古い版が入っている場合は、先に古い版を削除してからコピーしてください。

隔離属性を外します（未署名ビルドのため必要）。そのままコピー＆ペーストで使えます。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ReviMeter.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"ReviMeter.component"
```

#### 毎回コマンドを入力しなくて済む方法（Automator のフォルダアクション）

一度設定しておくと、プラグインをコピー先フォルダへ入れた時点で隔離属性が自動で外れるので、上のコマンドを毎回入力しなくて済みます。

1. Automator を起動し、新規書類で「フォルダアクション」を選びます
2. 画面上部で、対象フォルダに `~/Library/Audio/Plug-Ins/VST3` を指定します
3. 左側のライブラリから「シェルスクリプトを実行」を右側へドラッグします
4. シェルは `/bin/bash`、**入力の引き渡し方法は「引数として」に変更**します（「stdinへ」のままだとファイル名が渡らず、動きません）
5. スクリプト欄に次を貼り付けます

```sh
for f in "$@"
do
    case "$f" in
        *.vst3|*.component)
            xattr -dr com.apple.quarantine "$f"
            ;;
    esac
done
```

6. 名前を付けて保存します（例：`VST3検疫解除`）
7. AU（`.component`）も使う場合は、対象フォルダを `~/Library/Audio/Plug-Ins/Components` にした同じフォルダアクションをもう1つ作ります

注意：このフォルダへ入れた `.vst3` / `.component` は、出所を問わず自動で隔離属性が外れます。自分でビルドしたものや、信頼できる入手先のものだけを入れてください。DAW で認識されないときは、上のコマンドを手動で実行してください。

最後に DAW でプラグインを再スキャンしてください。

## Licence

AGPLv3. See LICENSE.
