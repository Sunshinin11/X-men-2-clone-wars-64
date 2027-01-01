# Gerador de ROM do X-Men 2: Clone Wars 64 para Windows. O cartucho da pessoa entra, a ROM do N64 sai.
import shutil
from romkit import *
SHA = '61409e6cf6065ab67d8952b891d8edcf47777193'; SAIDA = 'X-Men 2 64.z64'
def smd(d):                                 # formato antigo .smd: 512 bytes de cabecalho e blocos de 16 KB com os bytes separados
    d = d[512:]; o = bytearray(len(d))
    for i in range(0, len(d) - 16383, 16384): o[i:i + 16384:2] = d[i + 8192:i + 16384]; o[i + 1:i + 16384:2] = d[i:i + 8192]
    return bytes(o)
def confere(p):
    n = os.path.getsize(p); q = []
    if p.lower().endswith('.zip'):
        import zipfile
        try:
            with zipfile.ZipFile(p) as z: q = [z.read(i) for i in z.infolist() if 0x200000 <= i.file_size <= 0x200200]
        except (zipfile.BadZipFile, RuntimeError, NotImplementedError): return None
    elif 0x200000 <= n <= 0x200200: q = [le(p)]
    for d in q:
        for c in (d, smd(d) if len(d) == 0x200200 else b''):
            if hashlib.sha1(c).hexdigest() == SHA: return c
    return None
def acha():
    errado = 0; quais = lambda p: p.lower().endswith(('.bin', '.md', '.gen', '.smd', '.zip', '.68k'))
    for p in arquivos(quais):
        d = confere(p)
        if d: return d
        errado += os.path.getsize(p) in (0x200000, 0x200200)
    print('No X-Men 2 cartridge file found in this folder. Pick it in the window that opened.')
    p = janela('X-Men 2: Clone Wars cartridge file', '*.bin;*.md;*.gen;*.smd;*.zip'); d = confere(p) if p else None
    if d: return d
    raise Erro(('The file you have is not the right version.\n' if errado or p else '') + 'Put the .bin or .md file of YOUR X-Men 2: Clone Wars cartridge (Genesis / Mega Drive, USA/Europe, 2 MB)\nin the same folder as BUILD ROM.bat and try again.\nSHA-1 of the right file: ' + SHA)
def faz():
    d = acha(); print('Right cartridge. It takes a minute or two.\n')
    raiz = W + '/x'; os.makedirs(raiz + '/build/n64/native_audio'); grava(raiz + '/game/xmen2.bin', d)
    with Etapa(1, 3, 'Instruments and voices'): bake(raiz)
    with Etapa(2, 3, 'Fitting the sounds'): roda('trim-audio', raiz + '/build/n64/native_audio')
    a = raiz + '/build/n64/native_audio/'; f = W + '/fs/'; shutil.move(a + 'voices_v.pcm', f + 'voices.pcm'); shutil.move(a + 'voices_v.idx', f + 'voices.idx'); grava(f + 'xmen2.bin', d)
    with Etapa(3, 3, 'Building the ROM'): monta('xmen2_heavy_60_opt', SAIDA, 'XMen2 Clone Wars', ['--savetype', 'none'])
def bake(raiz):                             # este programa usa caminhos fixos: roda dentro da pasta de trabalho
    r = subprocess.run([ferramenta('bake-audio')], cwd=raiz, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode: raise Erro('bake-audio failed (code %d).' % r.returncode)
if __name__ == '__main__': principal('X-Men 2: Clone Wars', SAIDA, 1, faz, 'It needs the Expansion Pak.')
