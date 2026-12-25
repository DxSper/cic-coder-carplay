# -*- coding: utf-8 -*-
"""Balayage catalogue (#4) : pour CHAQUE version du catalogue (src/catalog.h), le verdict
doit etre APPLICABLE ; pour un echantillon de versions ABSENTES, il doit etre REFUSE.
Methode : stage vert F30, on ne change que CAF_ID bytes 5,6,7 = version (la cle verdict),
puis `remotehmi_writer write-hmi` NON ARME -> rc=3 (applicable, dry-run) / rc=2 (absente).
write-hmi calcule le verdict (catalogue + temoins + MFi + prefixe signature) SANS
reconstruction signee : changer CAF_ID n'affecte donc QUE la cle verdict (pas la coherence
du 648 signe, contrairement a write-signed). Aucune ecriture (desarme). Banc out-accel."""
import sys, os, re, shutil, subprocess
from pathlib import Path
sys.path.insert(0,"."); import cicvm, fastmatrix
REPO=Path(r"C:/Users/despe/BMW-F30/cic-coder-carplay"); MAT=Path(r"C:/Users/despe/BMW-F30/09-Research/_usbwork/e2p_matrix")
UNT=Path(r"C:/Users/despe/BMW-F30/09-Research/_untrusted"); MKFAT=Path(r"C:/Users/despe/BMW-F30/09-Research/_usbwork/mkfat16.py")
f30=(UNT/"f30_real648.bin").read_bytes(); rsig=(UNT/"f30_realsig.bin").read_bytes()
B=dict(HMI=f30[0:120],ExBox=f30[120:240],Audio_System=f30[240:360],Telefon_Telematik_Online=f30[360:440],System_Adjustment=f30[440:540],APIX=f30[540:640],CAF_ID=f30[640:648],SIG=rsig,BHMI=f30[0:120])
EEP={"HMI":"/dev/eeprom/Coding/Cod_Master/HMI","ExBox":"/dev/eeprom/Coding/Cod_Master/ExBox","Audio_System":"/dev/eeprom/Coding/Cod_Master/Audio_System","Telefon_Telematik_Online":"/dev/eeprom/Coding/Cod_Master/Telefon_Telematik_Online","System_Adjustment":"/dev/eeprom/Coding/Cod_Master/System_Adjustment","APIX":"/dev/eeprom/Coding/Cod_Master/APIX","CAF_ID":"/dev/eeprom/Coding/Cod_Master/CAF_ID","SIG":"/dev/eeprom/Coding/Signature","BHMI":"/dev/eeprom/Coding/Cod_Backup/HMI"}

# --- cles catalogue, lues depuis la source (reste synchro avec le writer) ---
cat_txt=(REPO/"src/catalog.h").read_text(errors="replace")
VERS=sorted(set(re.findall(r'"(\d{3}_\d{3}_\d{3})"', cat_txt)))
# echantillon de versions ABSENTES (verifiees hors catalogue)
OMIT=[v for v in ("006_008_004","005_018_015","007_009_009","000_000_000","099_099_099") if v not in VERS]
def caf_for(ver):
    a,b,c=(int(x) for x in ver.split("_")); x=bytearray(B["CAF_ID"]); x[5],x[6],x[7]=a,b,c; return bytes(x)

def build(img):
    d=str(img)+".d"; shutil.rmtree(d,ignore_errors=True)
    os.makedirs(d+"/CFW"); os.makedirs(d+"/stage"); os.makedirs(d+"/run/key/MFI"); os.makedirs(d+"/run/BACKUP")
    (Path(d)/"CFW/remotehmi_writer").write_bytes((REPO/"out/remotehmi_writer").read_bytes())
    (Path(d)/"CFW/e2pdump").write_bytes((MAT/"e2pdump").read_bytes())
    (Path(d)/"run/BACKUP/.keep").write_bytes(b"")
    (Path(d)/"run/key/MFI/identity.pk8").write_bytes((REPO/"key/MFI/identity.pk8").read_bytes())
    (Path(d)/"run/key/MFI/certificate.p7b").write_bytes((REPO/"key/MFI/certificate.p7b").read_bytes())
    for k,v in B.items(): (Path(d)/"stage"/k).write_bytes(bytes(v))
    for ver in VERS+OMIT: (Path(d)/"stage"/("caf_"+ver)).write_bytes(caf_for(ver))
    subprocess.run([sys.executable,"-I",str(MKFAT),d,str(img)],check=True,stdout=subprocess.DEVNULL)

vm=cicvm.VM("catsweep")
def g(c,t=40):
    try: return vm.sh(c,t)[0]
    except Exception as ex: return "ERR:%s"%ex
def run_verdict(u):
    o=g("CIC_USB_DIR=%s /tmp/rhw write-hmi; echo rc=$?"%u,60)
    m=re.search(r"rc=(-?\d+)",o); return (int(m.group(1)) if m else None), o
total_ok=False
try:
    vm.snap("read", fastmatrix.READY.as_posix()); vm.shell()
    img=vm.dir/"cs.img"; build(img); mnt=vm.stick(img)
    g("cp %s/CFW/remotehmi_writer /tmp/rhw; chmod 755 /tmp/rhw"%mnt)
    u="%s/run"%mnt
    # stage vert une fois (HMI/ExBox/.../SIG/BHMI), CAF_ID change par iteration
    for k in ("HMI","ExBox","Audio_System","Telefon_Telematik_Online","System_Adjustment","APIX","SIG","BHMI"):
        g("cp %s/stage/%s %s"%(mnt,k,EEP[k]))
    g("cp %s/CFW/e2pdump /tmp/e2pd; chmod 755 /tmp/e2pd"%mnt)
    def state(): return re.findall(r"^D[012] .*",g("/tmp/e2pd"),re.M)
    start=state()
    npass=0; nfail=0; fails=[]
    print("=== catalogue : %d versions (attendu rc=3 applicable) ==="%len(VERS))
    for ver in VERS:
        g("cp %s/stage/caf_%s %s"%(mnt,ver,EEP["CAF_ID"])); g("sync")
        rc,o=run_verdict(u); ok=(rc==3 and "verdict : jeu applicable" in o and "DRY-RUN (non arme)" in o and ver in o)
        npass+=ok; nfail+=(not ok)
        if not ok: fails.append("%s rc=%s(att3)"%(ver,rc)); print("  [FAIL] %s rc=%s (att 3)"%(ver,rc))
    print("  -> %d/%d applicables OK"%(npass,len(VERS)))
    print("=== absentes : %d (attendu rc=2 refuse) ==="%len(OMIT))
    opass=0
    for ver in OMIT:
        g("cp %s/stage/caf_%s %s"%(mnt,ver,EEP["CAF_ID"])); g("sync")
        rc,o=run_verdict(u); ok=(rc==2 and "build %s absent du catalogue"%ver in o)
        opass+=ok
        print("  [%s] %s rc=%s (att 2 absente)"%("PASS" if ok else "FAIL",ver,rc))
        if not ok: fails.append("%s rc=%s(att2)"%(ver,rc))
    unchanged = len(start)==3 and state()==start
    if not unchanged: fails.append("EEPROM modifiee ou illisible")
    total_ok = (len(VERS)>0 and nfail==0 and opass==len(OMIT) and unchanged)
    print("\n================= RESUME BALAYAGE =================")
    print("  catalogue applicables : %d/%d"%(npass,len(VERS)))
    print("  absentes refusees     : %d/%d"%(opass,len(OMIT)))
    print("  EEPROM inchangee      : %s"%unchanged)
    print("  VERDICT: %s"%("SWEEP PASS" if total_ok else "SWEEP FAIL : "+"; ".join(fails)))
finally: vm.stop()
sys.exit(0 if total_ok else 1)
