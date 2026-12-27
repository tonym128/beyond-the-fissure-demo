"""film.py CORE GAME LABELS OUT.npy FIRST COUNT: films the recorded run at the speed it really has, 25 pictures a second, from the game's picture FIRST on."""
import sys
from pathlib import Path
target, begin, count = sys.argv[4], int(sys.argv[5]), int(sys.argv[6]); sys.argv = sys.argv[:4] + [str(Path(target).parent), "1"]
s = (Path(__file__).parent / "watch.py").read_text(); exec(s[:s.index("last3 = []")])
for _ in range(60): core.retro_run()      # the memory is not cleared before that
while at("shown", 2) < begin: core.retro_run()
film = []
for n in range(count * 12 // 5 + 1):
    if n * 5 // 12 >= len(film): film.append(picture()[:240, :256])
    core.retro_run()
np.save(target, np.array(film[:count])); print(len(film[:count]), "pictures, up to the game's", at("shown", 2))
