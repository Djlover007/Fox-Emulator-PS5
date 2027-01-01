# Packt Schriften, Logo, Zertifikate, Katalog und Handy-Seite als Assembler-Datei ins Programm
import sys
from PIL import Image
aus, ca = sys.argv[1], sys.argv[2]
open(aus + '/logo.rgba', 'wb').write(Image.open('assets/icon0.png').convert('RGBA').resize((512, 512)).tobytes())
D = [('a_fett', 'assets/Inter-Bold.otf'), ('a_normal', 'assets/Inter-Medium.otf'), ('a_logo', aus + '/logo.rgba'), ('a_ca', ca), ('a_katalog', 'assets/katalog.json'), ('a_handy', 'assets/handy.html')]
with open(aus + '/daten.s', 'w') as f:
    f.write('.section .rodata\n')
    for n, p in D:
        f.write(f'.globl {n}\n.globl {n}_n\n.balign 16\n{n}:\n.incbin "{p}"\n{n}_ende:\n.byte 0\n.balign 4\n{n}_n:\n.long {n}_ende-{n}\n')
    f.write('.section .note.GNU-stack,"",@progbits\n')
