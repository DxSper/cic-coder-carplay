# -*- coding: utf-8 -*-
"""Joint de banc CI (spec G) -- tests obligatoires au merge du writer CIC CarPlay.
Tout sur banc out-accel (flash volatile, isole). Oracle d'etat = e2pdump (flush+read).
Writer = cic-coder-carplay/out/remotehmi_writer (frais). Faute = libfault.so (LD_PRELOAD).
Baseline VERT = EEPROM stage avec la paire reelle F30 (f30_real648 + f30_realsig),
CAF_ID -> version 007_006_059 (au catalogue). Rien sur voiture."""
import sys, os, time, struct, shutil, subprocess
from pathlib import Path
sys.path.insert(0, "."); import cicvm, fastmatrix

REPO = Path(r"C:/Users/despe/BMW-F30/cic-coder-carplay")
MAT  = Path(r"C:/Users/despe/BMW-F30/09-Research/_usbwork/e2p_matrix")
UNT  = Path(r"C:/Users/despe/BMW-F30/09-Research/_untrusted")
ACC  = Path(r"C:/Users/despe/BMW-F30/09-Research/_usbwork/e2p_accel")
MKFAT= Path(r"C:/Users/despe/BMW-F30/09-Research/_usbwork/mkfat16.py")

f30   = (UNT/"f30_real648.bin").read_bytes()
rsig  = (UNT/"f30_realsig.bin").read_bytes()
mod648= (ACC/"_mod648.bin").read_bytes()
modsig= (ACC/"_modsig.bin").read_bytes()
assert len(f30)==648 and len(rsig)==132 and len(mod648)==648 and len(modsig)==132

# blocs de base (mapping NCD prouve)
B = dict(
  HMI=f30[0:120], ExBox=f30[120:240], Audio_System=f30[240:360],
  Telefon_Telematik_Online=f30[360:440], System_Adjustment=f30[440:540],
  APIX=f30[540:640], CAF_ID=f30[640:648], SIG=rsig, BHMI=f30[0:120])
# variantes
cafid_omit = bytearray(B["CAF_ID"]); cafid_omit[5],cafid_omit[6],cafid_omit[7]=6,8,4   # 006_008_004 absent
hmi_b19    = bytearray(B["HMI"]);    hmi_b19[19]=0x20                                   # temoin hors
sig_bad    = bytearray(B["SIG"]);    sig_bad[0]=0xFF                                    # prefixe != 00000020
hmi_target = mod648[0:120]                                                              # deja code

# chemins EEPROM (ordre de stage)
EEP = {
 "HMI":"/dev/eeprom/Coding/Cod_Master/HMI",
 "ExBox":"/dev/eeprom/Coding/Cod_Master/ExBox",
 "Audio_System":"/dev/eeprom/Coding/Cod_Master/Audio_System",
 "Telefon_Telematik_Online":"/dev/eeprom/Coding/Cod_Master/Telefon_Telematik_Online",
 "System_Adjustment":"/dev/eeprom/Coding/Cod_Master/System_Adjustment",
 "APIX":"/dev/eeprom/Coding/Cod_Master/APIX",
 "CAF_ID":"/dev/eeprom/Coding/Cod_Master/CAF_ID",
 "SIG":"/dev/eeprom/Coding/Signature",
 "BHMI":"/dev/eeprom/Coding/Cod_Backup/HMI"}

def build_stick(img):
    d = str(img)+".d"; shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d+"/CFW"); os.makedirs(d+"/stage"); os.makedirs(d+"/MFI")
    # outils
    (Path(d)/"CFW/remotehmi_writer").write_bytes((REPO/"out/remotehmi_writer").read_bytes())
    (Path(d)/"CFW/libfault.so").write_bytes((MAT/"libfault.so").read_bytes())
    (Path(d)/"CFW/e2pdump").write_bytes((MAT/"e2pdump").read_bytes())
    (Path(d)/"MFI/identity.pk8").write_bytes((REPO/"key/MFI/identity.pk8").read_bytes())
    (Path(d)/"MFI/certificate.p7b").write_bytes((REPO/"key/MFI/certificate.p7b").read_bytes())
    # blocs de stage (base + variantes)
    st = Path(d)/"stage"
    for k,v in B.items(): (st/k).write_bytes(bytes(v))
    (st/"CAF_ID_OMIT").write_bytes(bytes(cafid_omit))
    (st/"HMI_B19").write_bytes(bytes(hmi_b19))
    (st/"SIG_BAD").write_bytes(bytes(sig_bad))
    (st/"HMI_TARGET").write_bytes(bytes(hmi_target))
    (st/"SIG_MOD").write_bytes(bytes(modsig))
    # usbdirs par case, pre-construits (key/MFI + BACKUP/.keep), FAT gere les sous-dirs
    import shutil as _sh
    for tag,with_mfi in (("1a",1),("1b",1),("1c",1),("1d",0),("3",1),("pos",1),("2",1),("6",1),("dbg",1)):
        ud=Path(d)/("run_"+tag)
        os.makedirs(ud/"BACKUP", exist_ok=True)
        (ud/"BACKUP/.keep").write_bytes(b"")
        if with_mfi:
            os.makedirs(ud/"key/MFI", exist_ok=True)
            (ud/"key/MFI/identity.pk8").write_bytes((REPO/"key/MFI/identity.pk8").read_bytes())
            (ud/"key/MFI/certificate.p7b").write_bytes((REPO/"key/MFI/certificate.p7b").read_bytes())
        else:
            os.makedirs(ud/"key", exist_ok=True); (ud/"key/.keep").write_bytes(b"")
    subprocess.run([sys.executable,"-I",str(MKFAT),d,str(img)],check=True,stdout=subprocess.DEVNULL)

def g(c,t=60):
    try: return vm.sh(c,t)
    except Exception as ex: return ("ERR:%s"%ex,-1)
def gg(c,t=60): return g(c,t)[0]

RESULTS=[]
def check(name, cond, detail):
    RESULTS.append((name,bool(cond),detail))
    print("[%s] %-28s %s"%("PASS" if cond else "FAIL", name, detail))

def e2pdump(usb):
    """-> dict D0=HMI,D1=Signature,D2=mirror (bytes). flush-first independent read."""
    o=gg("/tmp/e2pd")
    r={}
    for line in o.splitlines():
        p=line.split()
        if len(p)>=3 and p[0] in ("D0","D1","D2"):
            r[p[0]]=bytes.fromhex(p[2])
    return r

def stage(mnt, overrides=None):
    ov=overrides or {}
    for k in ("HMI","ExBox","Audio_System","Telefon_Telematik_Online","System_Adjustment","APIX","CAF_ID","SIG","BHMI"):
        src = ov.get(k, k)   # nom de fichier stage
        gg("cp %s/stage/%s %s"%(mnt, src, EEP[k]))
    gg("sync")

def new_usb(mnt, tag, with_mfi=True):
    return "%s/run_%s"%(mnt,tag)   # pre-construit dans l'image FAT

def run_writer(usb, mode, armed=True, preload=None, faultenv=""):
    env="CIC_USB_DIR=%s"%usb
    if preload: env+=" LD_PRELOAD=%s"%preload
    if faultenv: env+=" "+faultenv
    cmd="%s /tmp/rhw %s%s; echo rc=$?"%(env, mode, " --arm" if armed else "")
    o,_=g(cmd,120)
    rc=None
    for line in o.splitlines():
        if line.startswith("rc="):
            try: rc=int(line[3:])
            except: rc=None
    return rc,o

if __name__=="__main__":
  vm=cicvm.VM("ci_gate")
  try:
      vm.snap("read", fastmatrix.READY.as_posix()); vm.shell()
      img=vm.dir/"ci.img"; build_stick(img)
      mnt=vm.stick(img); print("mount:",mnt)
      # deployer outils executables hors FAT (noexec)
      gg("cp %s/CFW/remotehmi_writer /tmp/rhw; chmod 755 /tmp/rhw"%mnt)
      gg("cp %s/CFW/e2pdump /tmp/e2pd; chmod 755 /tmp/e2pd"%mnt)
      gg("cp %s/CFW/libfault.so /tmp/libfault.so"%mnt)
      print("writer:", gg("ls -l /tmp/rhw").strip())

      TGT_B19=0xcc
      # ---------- CASE 1a : version absente ----------
      u=new_usb(mnt,"1a"); stage(mnt, {"CAF_ID":"CAF_ID_OMIT"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed")
      after=e2pdump(u)
      check("1a_version_absente", rc==2 and before==after,
            "rc=%s (att 2) etat_inchange=%s"%(rc, before==after))

      # ---------- CASE 1b : temoin hors valeurs ----------
      u=new_usb(mnt,"1b"); stage(mnt, {"HMI":"HMI_B19"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("1b_temoin_hors", rc==2 and before==after,
            "rc=%s (att 2) b19=0x%02x inchange=%s"%(rc, after.get("D0",b"\0"*20)[19], before==after))

      # ---------- CASE 1c : Signature corrompue ----------
      u=new_usb(mnt,"1c"); stage(mnt, {"SIG":"SIG_BAD"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("1c_signature_corrompue", rc==2 and before==after,
            "rc=%s (att 2) prefixe=%s inchange=%s"%(rc, after.get("D1",b"")[:4].hex(), before==after))

      # ---------- CASE 1d : MFi absent ----------
      u=new_usb(mnt,"1d",with_mfi=False); stage(mnt)
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("1d_mfi_absent", rc==2 and before==after,
            "rc=%s (att 2) inchange=%s"%(rc, before==after))

      # ---------- CASE 3 : no-op deja code (HMI target + Signature RE-SIGNEE coherente) ----------
      # Reconstruction reussit (Signature == re-sign du 648 avec HMI target) PUIS DEJA_CODE -> rc=3.
      u=new_usb(mnt,"3"); stage(mnt, {"HMI":"HMI_TARGET","BHMI":"HMI_TARGET","SIG":"SIG_MOD"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("3_no_op_deja_code", rc==3 and before==after,
            "rc=%s (att 3 DEJA_CODE coherent) inchange=%s"%(rc, before==after))

      # ---------- POSITIF : write-signed vert ----------
      u=new_usb(mnt,"pos"); stage(mnt)
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      ok = (rc==0 and after.get("D0",b"\0"*20)[19]==TGT_B19 and after.get("D1",b"")[:4]==bytes.fromhex("00000020")
            and after.get("D0")==after.get("D2") and before.get("D0")!=after.get("D0"))
      check("positif_write_signed", ok,
            "rc=%s (att 0) b19=0x%02x sigpref=%s miroir=HMI:%s"%(
              rc, after.get("D0",b"\0"*20)[19], after.get("D1",b"")[:4].hex(), after.get("D0")==after.get("D2")))

      # ---------- CASE 2 : rollback interne via le knob CIC_FAULT_AFTER=hmi (rc=4) ----------
      # Le writer ecrit le HMI puis la faute fait ECHOUER l'ecriture de la Signature -> run_sequence
      # fait le rollback -> rc=4, HMI/Signature/miroir reviennent a l'etat de depart, SANS revert externe.
      u=new_usb(mnt,"2"); stage(mnt)
      start=e2pdump(u)
      rc,log=run_writer(u,"write-signed",faultenv="CIC_FAULT_AFTER=hmi")
      end=e2pdump(u)
      restored = (end.get("D0")==start.get("D0") and end.get("D1")==start.get("D1") and end.get("D2")==start.get("D2"))
      check("2_rollback_CIC_FAULT_AFTER", rc==4 and restored,
            "rc=%s (att 4 rollback interne) ; depart_restaure=%s HMI=0x%02x Sig_pref=%s"%(
              rc, restored, end.get("D0",b"\0"*20)[19], end.get("D1",b"")[:4].hex()))
      # ---------- CASE 6 : etat incoherent / mix (HMI target + Signature ORIGINE) ----------
      # La reconstruction tourne AVANT DEJA_CODE (fix d2d4605) : re-sign(648 avec HMI target) != Signature
      # origine -> reconstruction impossible -> refuse rc=2, 0 octet.
      u=new_usb(mnt,"6"); stage(mnt, {"HMI":"HMI_TARGET"})   # Signature = realsig (origine), incoherente
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("6_mix_incoherent_refuse", rc==2 and before==after,
            "rc=%s (att 2 reconstruction impossible) inchange=%s"%(rc, before==after))

      print("\n================= RESUME =================")
      npass=sum(1 for _,c,_ in RESULTS if c)
      for n,c,d in RESULTS: print("  %-28s %s"%(n,"PASS" if c else "FAIL"))
      print("  TOTAL: %d/%d PASS"%(npass,len(RESULTS)))
  finally:
      vm.stop()

  # ---------- CASE 4 & 5 : notes ----------
  print("[NOTE] 4_edit_set_test            HOST-only (toolchain SH4 absent du banc) : src/edit_set_test.c, deja VERT chez le proprietaire du writer. Non rejoue ici (fixtures MFi host).")
  print("[NOTE] 5_menu_molette             BLOQUE hors-bande : dxmenu (out/dxmenu, rebuild OK) s enregistre (lmgrRegisterDisplayable cid=300 OK) mais collect() ne trouve AUCUNE surface dessinable -> log 'no surface' -> sortie avant la state machine. Le HMI du banc possede display 0 ; le VFB du displayable fraichement enregistre n est pas compose sans le handshake compositeur in-band (meme mur que le rendu HMI hors-bande). La nav molette (cicvm.Knob rotate/push -> HmiMain, dxmenu lit via /proc/as) est prete ; il faut un lancement IN-BAND du menu (spawn par le HMI) ou liberer une surface.")
