"""Export 大肥魚 from the Windows studio and make the subtitled 2D demo (WSL)."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_STORED
import os
import struct

ROOT = Path(__file__).resolve().parents[1]
STAGE = Path(os.environ.get('GEMINI_STAGE', '/mnt/c/tmp/GeminiCursor-build')).resolve() / 'build'
DIST = ROOT / 'dist'
FPS = 30
# Studio clip order, number of cells at 30 fps, key pose, input caption.
CLIPS = [
    ('待機', 120, .14, '靜止'),
    ('散步', 24, .23, '慢慢移動'),
    ('快跑', 15, .20, '快速移動'),
    ('坐下', 90, .55, '靜置 4 秒'),
    ('打盹', 60, .31, '靜置 12 秒'),
    ('熟睡', 120, .55, '靜置 22 秒'),
    ('伸懶腰', 45, .58, '喚醒'),
    ('水花拍', 18, .08/.6, '左鍵'),
    ('眨眼重拍', 18, .08/.6, '右鍵'),
    ('最強', 21, .45, '中鍵'),
    ('追泡泡', 30, .24, '按住左鍵拖曳'),
    ('想一想', 60, .28, '忙碌游標'),
    ('翻滾', 24, .49, '滾輪'),
    ('歡呼', 36, .45, '連按兩下左鍵'),
    ('轉圈', 54, .15, '輕晃滑鼠'),
    ('暈乎乎', 72, .75, '大幅甩動滑鼠'),
]


def export(archive, temp):
    index = ['大肥魚　2D 動作素材', '',
             '單格為 1200 × 1200 透明 PNG。序列圖每格 256 × 256，每列 10 格。',
             '從左上角逐列播放，每秒 30 格。最後一列未使用的格子全透明。', '']
    for i, (name, count, pose, _) in enumerate(CLIPS):
        label = f'{i + 1:02}-{name}'
        index.append(f'{label}　{count} 格')
        for mode, folder, size in [(10, '單格', (1200, 1200)),
                                   (11, '序列圖', (2560, 256 * ((count + 9) // 10)))]:
            frame = temp / f'{i}-{mode}.png'
            run([STAGE/'studio-test.exe', frame.name, str(mode), str(i), str(pose), '1', '5'],
                cwd=temp, check=True)
            with frame.open('rb') as png:
                png.seek(16)
                if struct.unpack('>IIBB', png.read(10)) != (*size, 8, 6):
                    raise ValueError(f'Unexpected PNG dimensions or channels in {frame.name}')
            archive.write(frame, f'大肥魚/{folder}/{label}.png')
    archive.writestr('大肥魚/動作一覽.txt', ('\r\n'.join(index)+'\r\n').encode('utf-8-sig'))


def preview(temp, frames):
    # Shorten the pauses, repeat the short gaits, keep all gestures at playback speed.
    order = [0, 7, 8, 9, 13, 1, 2, 10, 12, 14, 15, 11, 3, 4, 5, 6, 13]
    cues, captions = [], []
    frame = 0
    for i in order:
        name, count, _, control = CLIPS[i]
        if not (temp/f'{i}-0000.png').exists():
            run([STAGE/'render.exe', str(i), str(i), '0', '0', '0', '704', '560', str(count),
                 '0', '5'], cwd=temp, check=True)
        start = frame
        for j in range({0: 45, 1: 48, 2: 45, 10: 48, 5: 93}.get(i, count)):
            (frames/f'{frame:04}.png').symlink_to(temp/f'{i}-{j % count:04}.png')
            frame += 1
        if i in (7, 8, 9, 12, 13, 14, 15):
            sound = 'pat' if i in (7, 8) else 'click' if i == 9 else 'bubble' if i == 13 else 'spin'
            cues.append((sound, round(1000 * start / FPS)))
        captions.append(f"drawtext=fontfile=/mnt/c/Windows/Fonts/msjhbd.ttc:fontsize=29:"
                        f"text='{control}   ·   {name}':fontcolor=0x24366a:x=(w-tw)/2:y=708:"
                        f"enable='between(n,{start},{frame-1})'")
    layers = [f'gradients=s=768x768:r={FPS}:c0=0xffffff:c1=0xe2efff:t=radial:'
              'x0=384:y0=375:x1=816:y1=720:speed=0[bg]',
              '[bg][0:v]overlay=32:32:shortest=1:format=auto,'
              'drawtext=fontfile=/mnt/c/Windows/Fonts/msjhbd.ttc:fontsize=31:text=大肥魚:'
              'fontcolor=0x24366a:x=38:y=35,'
              'drawtext=fontfile=/mnt/c/Windows/Fonts/seguisb.ttf:fontsize=22:text=DeepSeek  /  2D:'
              'fontcolor=0x4660a3:x=w-tw-38:y=39,' + ','.join(captions) + ',format=yuv420p[video]']
    inputs = []
    for n, (sound, delay) in enumerate(cues, 1):
        inputs += ['-i', ROOT/f'art/{sound}.wav']
        layers.append(f'[{n}:a]adelay={delay}[a{n}]')
    layers.append(''.join(f'[a{i+1}]' for i in range(len(cues))) +
                  f'amix=inputs={len(cues)}:normalize=0,apad=whole_dur={frame/FPS:.6f}[audio]')
    run(['ffmpeg', '-v', 'error', '-y', '-threads', '2', '-framerate', str(FPS),
         '-i', frames/'%04d.png', *inputs, '-filter_complex_threads', '2',
         '-filter_complex', ';'.join(layers), '-map', '[video]', '-map', '[audio]', '-shortest',
         '-c:v', 'libx264', '-crf', '15', '-threads', '3', '-c:a', 'aac', '-movflags',
         '+faststart', ROOT/'docs/DeepSeek.mp4'], check=True)
    print(f'DeepSeek.mp4: {frame} frames, {frame/FPS:.2f} s')


if __name__ == '__main__':
    pack = DIST/'DeepSeek-2D.zip'
    with TemporaryDirectory(dir=STAGE) as art, TemporaryDirectory(dir=ROOT/'build') as work:
        with ZipFile(pack.with_suffix('.part'), 'w', compression=ZIP_STORED) as out:
            export(out, Path(art))
        with ZipFile(pack.with_suffix('.part')) as check:
            if check.testzip() is not None:
                raise ValueError('Invalid DeepSeek archive')
        pack.with_suffix('.part').replace(pack)
        preview(Path(art), Path(work))
