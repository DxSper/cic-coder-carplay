# -*- coding: utf-8 -*-
"""Joint de banc CI (spec G) -- tests obligatoires au merge du writer CIC CarPlay.
Tout sur banc out-accel (flash volatile, isole). Oracle d'etat = e2pdump (flush+read).
Writer = cic-coder-carplay/out/remotehmi_writer (frais). Faute = libfault.so (LD_PRELOAD).
Baseline VERT = EEPROM stage avec la paire reelle F30 (f30_real648 + f30_realsig),
CAF_ID -> version 007_006_059 (au catalogue). Rien sur voiture."""
import sys, os, time, re, struct, shutil, subprocess
from pathlib import Path
sys.path.insert(0, "."); import cicvm, fastmatrix

REPO = Path(__file__).resolve().parents[2]
RESEARCH = Path(os.environ.get("CIC_RESEARCH", REPO.parent / "09-Research"))
MAT  = RESEARCH / "_usbwork/e2p_matrix"
UNT  = RESEARCH / "_untrusted"
ACC  = RESEARCH / "_usbwork/e2p_accel"
MKFAT= RESEARCH / "_usbwork/mkfat16.py"
FAULTLIB = MAT/"libfault.so"
LIBS = RESEARCH / "CIC-Coder-CFW/build/dxcoder"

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
    (Path(d)/"CFW/libfault.so").write_bytes(FAULTLIB.read_bytes())
    (Path(d)/"CFW/e2pdump").write_bytes((MAT/"e2pdump").read_bytes())
    # outils menu (case 5) : dxmenu + libs graphiques
    (Path(d)/"CFW/dxmenu").write_bytes((REPO/"out/dxmenu").read_bytes())
    (Path(d)/"CFW/libgf.so.1").write_bytes((LIBS/"libgf.so.1").read_bytes())
    (Path(d)/"CFW/libproject_qnxapp_collect_srvlayermanager_client.so").write_bytes((LIBS/"libproject_qnxapp_collect_srvlayermanager_client.so").read_bytes())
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
    # usbdir dedie au menu (case 5) : dxmenu y trouve le writer + le marqueur d'armement
    mu=Path(d)/"run_menu"
    os.makedirs(mu/"CFW"); os.makedirs(mu/"key/MFI"); os.makedirs(mu/"BACKUP")
    (mu/"BACKUP/.keep").write_bytes(b"")
    (mu/"CFW/remotehmi_writer").write_bytes((REPO/"out/remotehmi_writer").read_bytes())
    (mu/"CFW/fsprobe_write.marker").write_bytes(b"1\n")
    (mu/"key/MFI/identity.pk8").write_bytes((REPO/"key/MFI/identity.pk8").read_bytes())
    (mu/"key/MFI/certificate.p7b").write_bytes((REPO/"key/MFI/certificate.p7b").read_bytes())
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

RAMLOG=None   # chemin du log RAM de dxmenu, lu dans sa source (ecrit au fil de l'eau)
def ramlog():
    global RAMLOG
    if RAMLOG is None:
        RAMLOG=re.search(r'#define\s+RAMLOG\s+"([^"]+)"',(REPO/"src/dxmenu.c").read_text(errors="replace")).group(1)
    return RAMLOG

class MenuStep(Exception): pass

def menu_wait(pat, after=0, timeout=30, what=""):
    """Attend `pat` dans le log au-dela de `after` ; -> position de fin du motif."""
    end=time.monotonic()+timeout; log=""
    while time.monotonic()<end:
        log=menu_log(); m=re.search(pat,log[after:])
        if m: return after+m.end()
        time.sleep(0.2)
    raise MenuStep("pas de %s ; fin du log: %r"%(what or pat, log[-300:]))

def menu_log():
    # seules les lignes horodatees de dxmenu : ni echo de commande ni invite
    return "".join(l+"\n" for l in gg("cat %s"%ramlog(),20).splitlines() if re.match(r"\s*\d+\.\d\d ",l))

def menu_turn(n, after, timeout=15):
    """Tourne de n crans et attend que dxmenu en ait compte exactement n."""
    vm.knob.rotate(n); end=time.monotonic()+timeout; got=0
    while time.monotonic()<end:
        log=menu_log(); got=sum(int(x) for x in re.findall(r"knob turn=(-?\d+)",log[after:]))
        if got==n: return len(log)
        if abs(got)>abs(n): break
        time.sleep(0.2)
    raise MenuStep("rotation %d demandee, %d comptee"%(n,got))

def menu_push(state: int, sel: int, after: int) -> int:
    # Un seul appui : attendre sa réception dans la VM, pas un délai hôte.
    vm.knob.key(8,True)
    try:
        return menu_wait(r"knob turn=0 push=1 state=%d sel=%d\n"%(state,sel),after,45,"appui (page %d, ligne %d)"%(state,sel))
    finally:
        vm.knob.key(8,False)

def menu_start(mnt: str, verdict: int) -> int:
    """Lance dxmenu headless en arriere-plan ; -> position du log, molette prete, page menu, ligne 0."""
    # Le shell série persiste : attendre uniquement notre instance précédente.
    _,rc=g('if [ -n "$menu_pid" ]; then wait "$menu_pid"; unset menu_pid; fi',240)
    if rc: raise MenuStep("menu precedent non termine")
    gg("rm -f %s /tmp/DXMENU.TXT"%ramlog())
    _,rc=g("cd /tmp; DXMENU_HEADLESS=1 DXMENU_LOG=/tmp CIC_USB_DIR=%s/run_menu LD_LIBRARY_PATH=/tmp /tmp/dxmenu 300 60 </dev/null >/tmp/dxout 2>&1 & menu_pid=$!"%mnt)
    if rc: raise MenuStep("lancement dxmenu")
    menu_wait(r"verdict=%d "%verdict,0,30,"verdict %d"%verdict); menu_wait(r"page 0 visible",0,30)
    # L'invité a 60 s avant inactivité ; 30 s hôte peuvent expirer en plein scan.
    started=time.monotonic()
    at=menu_wait(r"rotary=1@\S+ push=1@\S+",0,120,"molette")
    print("molette detectee en %.2f s hote"%(time.monotonic()-started))
    time.sleep(0.5)                                                  # premiere lecture de reference de la molette
    return at

def menu_pick(row, at):
    """Va de la ligne 0 a `row`, appuie, attend la page de confirmation (reponse par defaut : NON)."""
    at=menu_turn(row,at); at=menu_push(0,row,at); at=menu_wait(r"page 1 visible",at,10)
    time.sleep(0.6)                                                  # garde dxmenu : 0,3 s apres affichage
    return at

def run_menu(mnt, confirm_yes):
    """APPLY puis OUI ou NON, pas a pas sur le log. -> (log, etat avant, etat avant la reponse, etat apres)"""
    stage(mnt); before=e2pdump(None)
    at=menu_pick(6,menu_start(mnt,1))                                # ligne 6 = APPLY
    if confirm_yes: at=menu_turn(1,at)
    mid=e2pdump(None)                                                # apres APPLY, avant la reponse
    at=menu_push(1,6,at)
    if confirm_yes:
        menu_wait(r"writer rc=-?\d+",at,60)
    else:
        at=menu_wait(r"page 0 visible",at,10,"retour au menu"); time.sleep(0.6)
        at=menu_turn(2,at); menu_push(0,8,at)                        # ligne 8 = CANCEL
    menu_wait(r"=== dxmenu end result=",at,40)
    return menu_log(), before, mid, e2pdump(None)

def menu_restore(mnt, verdict):
    """RESTORE ORIGINAL CODING puis OUI. -> (result, writer_rc)"""
    at=menu_pick(7,menu_start(mnt,verdict)); at=menu_turn(1,at); at=menu_push(1,7,at)
    menu_wait(r"=== dxmenu end result=",at,60)
    return tuple(int(x) for x in re.search(r"end result=(-?\d+) writer_rc=(-?\d+)",menu_log()).groups())

def full(d): return all(len(d.get(k,b""))==n for k,n in (("D0",120),("D1",132),("D2",120)))

def judge_menu(confirm_yes, log, before, mid, after):
    """Verdict pur (testable sans VM). Une preuve manquante est un echec, jamais un succes."""
    m=re.search(r"dxmenu end result=(-?\d+) writer_rc=(-?\d+)",log)
    if not (m and full(before) and full(mid) and full(after)): return False
    if "page 1 visible" not in log or before!=mid or before["D0"][19]!=0x44: return False
    spawned="confirmed on screen" in log or "writer rc=" in log
    if confirm_yes:
        return (spawned and m.groups()==("10","0") and after["D0"]==hmi_target==after["D2"] and after["D1"]==modsig)
    return not spawned and m.groups()==("0","-2") and after==before

def menu_case(name, mnt, confirm_yes):
    try: log,b,mid,a=run_menu(mnt,confirm_yes)
    except MenuStep as ex:
        check(name,False,"etape bloquee : %s"%ex); return
    m=re.search(r"end result=.*",log)
    check(name,judge_menu(confirm_yes,log,b,mid,a),"%s ; avant_reponse_inchange=%s ; apres b19=0x%02x"%(
        m.group(0) if m else "?", b==mid, a.get("D0",b"\0"*20)[19]))

if __name__=="__main__":
  vm=cicvm.VM("ci_gate")
  allpass=False
  try:
      vm.snap("read", fastmatrix.READY.as_posix()); vm.shell()
      img=vm.dir/"ci.img"; build_stick(img)
      mnt=vm.stick(img); print("mount:",mnt)
      # deployer outils executables hors FAT (noexec)
      gg("cp %s/CFW/remotehmi_writer /tmp/rhw; chmod 755 /tmp/rhw"%mnt)
      gg("cp %s/CFW/e2pdump /tmp/e2pd; chmod 755 /tmp/e2pd"%mnt)
      gg("cp %s/CFW/libfault.so /tmp/libfault.so"%mnt)
      # outils menu (case 5) hors FAT (noexec)
      gg("cp %s/CFW/dxmenu /tmp/dxmenu; chmod 755 /tmp/dxmenu"%mnt)
      gg("cp %s/CFW/libgf.so.1 /tmp/; cp %s/CFW/libproject_qnxapp_collect_srvlayermanager_client.so /tmp/"%(mnt,mnt))
      print("writer:", gg("ls -l /tmp/rhw").strip())

      TGT_B19=0xcc
      # ---------- CASE 1a : version absente ----------
      u=new_usb(mnt,"1a"); stage(mnt, {"CAF_ID":"CAF_ID_OMIT"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed")
      after=e2pdump(u)
      check("1a_version_absente", rc==2 and full(before) and before==after and "build 006_008_004 absent du catalogue" in log,
            "rc=%s (att 2) etat_inchange=%s"%(rc, before==after))

      # ---------- CASE 1b : temoin hors valeurs ----------
      u=new_usb(mnt,"1b"); stage(mnt, {"HMI":"HMI_B19"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("1b_temoin_hors", rc==2 and full(before) and before==after and "temoin REMOTE_HMI hors valeurs plausibles" in log,
            "rc=%s (att 2) b19=0x%02x inchange=%s"%(rc, after.get("D0",b"\0"*20)[19], before==after))

      # ---------- CASE 1c : Signature corrompue ----------
      u=new_usb(mnt,"1c"); stage(mnt, {"SIG":"SIG_BAD"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("1c_signature_corrompue", rc==2 and full(before) and before==after and "Signature non valide (prefixe FF000020)" in log,
            "rc=%s (att 2) prefixe=%s inchange=%s"%(rc, after.get("D1",b"")[:4].hex(), before==after))

      # ---------- CASE 1d : MFi absent ----------
      u=new_usb(mnt,"1d",with_mfi=False); stage(mnt)
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("1d_mfi_absent", rc==2 and full(before) and before==after and "prerequis CarPlay absents (MFi)" in log,
            "rc=%s (att 2) inchange=%s"%(rc, before==after))

      # ---------- CASE 3 : no-op deja code (HMI target + Signature RE-SIGNEE coherente) ----------
      # Reconstruction reussit (Signature == re-sign du 648 avec HMI target) PUIS DEJA_CODE -> rc=3.
      u=new_usb(mnt,"3"); stage(mnt, {"HMI":"HMI_TARGET","BHMI":"HMI_TARGET","SIG":"SIG_MOD"})
      before=e2pdump(u); rc,log=run_writer(u,"write-signed"); after=e2pdump(u)
      check("3_no_op_deja_code", rc==3 and full(before) and before==after and "DEJA CODE (Signature coherente)" in log,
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
      check("6_mix_incoherent_refuse", rc==2 and full(before) and before==after and "reconstruction impossible" in log,
            "rc=%s (att 2 reconstruction impossible) inchange=%s"%(rc, before==after))

      # ---------- CASE 5 : menu molette ; rien n'est ecrit sans OUI ----------
      # READY contient déjà le contrôleur annoncé et son compteur.
      menu_case("5b_menu_non_rien_ecrit", mnt, False)
      menu_case("5a_menu_oui_ecrit", mnt, True)

      print("\n================= RESUME =================")
      npass=sum(1 for _,c,_ in RESULTS if c)
      for n,c,d in RESULTS: print("  %-28s %s"%(n,"PASS" if c else "FAIL"))
      print("  TOTAL: %d/%d PASS"%(npass,len(RESULTS)))
      allpass = (npass==len(RESULTS)==10)
  finally:
      vm.stop()

  # ---------- CASE 4 : note ----------
  print("[NOTE] 4_edit_set_test            HOST-only (toolchain SH4 absent du banc) : src/edit_set_test.c, deja VERT chez le proprietaire du writer. Non rejoue ici (fixtures MFi host).")
  # exit 0 si tout PASS, 1 sinon : merge-gate appelable par un hook CI
  sys.exit(0 if allpass else 1)
