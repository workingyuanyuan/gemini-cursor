"""Make the 9-second strike demo with the Windows renderer and FFmpeg (WSL)."""
import os
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
STAGE = Path(os.environ.get('GEMINI_STAGE', '/mnt/c/tmp/GeminiCursor-build')).resolve() / 'build'
FPS = 60
CLIPS = {'idle': (0, 240), 'left': (7, 36), 'right': (8, 36), 'both': (9, 42)}


def preview():
    with TemporaryDirectory(dir=STAGE) as render, TemporaryDirectory(dir=ROOT/'build') as frames:
        for name, (clip, count) in CLIPS.items():
            run([STAGE/'render.exe', name, str(clip), '0', '-39', '4', '576', '445',
                 str(count), '0', '4'], cwd=render, check=True)

        delays = []
        index = 0
        for repeat, pause, clips in [(1, 28, CLIPS), (3, 24, CLIPS), (1, 32, ['idle'])]:
            for name in clips:
                if name != 'idle':
                    # The recorded transient peaks 56 ms into the sample.
                    delays.append(round((index+4*repeat)*1000/FPS)-56)
                count = pause if name == 'idle' else CLIPS[name][1]*repeat
                for frame in range(count):
                    i = frame if name == 'idle' else frame//repeat
                    (Path(frames)/f'{index:04}.png').symlink_to(Path(render)/f'{name}-{i:04}.png')
                    index += 1

        assert index == 9*FPS
        layers = ['color=c=0xeeeeef:s=576x576:r=60[bg]',
                  '[bg][0]overlay=shortest=1:format=auto,format=yuv420p[video]',
                  '[1]asplit=6' + ''.join(f'[a{i}]' for i in range(6))]
        layers.extend(f'[a{i}]adelay={ms}[p{i}]' for i, ms in enumerate(delays))
        layers.append(''.join(f'[p{i}]' for i in range(6)) +
                      'amix=inputs=6:normalize=0,apad=whole_dur=9[audio]')
        run(['ffmpeg', '-v', 'error', '-y', '-threads', '2', '-framerate', str(FPS),
             '-i', Path(frames)/'%04d.png', '-i', ROOT/'art/pat.wav', '-filter_complex_threads', '2',
             '-filter_complex', ';'.join(layers), '-map', '[video]', '-map', '[audio]', '-shortest',
             '-c:v', 'libx264', '-crf', '14', '-threads', '2', '-c:a', 'aac', '-movflags',
             '+faststart', ROOT/'docs/GeminiCat.mp4'], check=True)


if __name__ == '__main__':
    preview()
