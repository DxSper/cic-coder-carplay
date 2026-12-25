# -*- coding: utf-8 -*-
# Case 5 (menu iDrive): nav headless + assertion "pas d'ecriture sans OUI".
#   5-OUI : nav -> APPLY -> OUI -> writer rc=0, result=10, HMI code (b19=0xcc)
#   5-NON : nav -> APPLY -> pousser sans tourner (defaut yes=0) -> aucune ecriture (b19=0x44)
import sys, time, os, shutil, subprocess, re, threading
from pathlib import Path
sys.path.insert(0,"."); import cicvm, fastmatrix
REPO=Path(r"C:/Users/despe/BMW-F30/cic-coder-carplay"); MAT=Path(r"C:/Users/despe/BMW-F30/09-Research/_usbwork/e2p_matrix")
UNT=Path(r"C:/Users/despe/BMW-F30/09-Research/_untrusted"); LIBS=Path(r"C:/Users/despe/BMW-F30/09-Research/CIC-Coder-CFW/build/dxcoder")
MKFAT=Path(r"C:/Users/despe/BMW-F30/09-Research/_usbwork/mkfat16.py")
f30=(UNT/"f30_real648.bin").read_bytes(); rsig=(UNT/"f30_realsig.bin").read_bytes()
B=dict(HMI=f30[0:120],ExBox=f30[120:240],Audio_System=f30[240:360],Telefon_Telematik_Online=f30[360:440],System_Adjustment=f30[440:540],APIX=f30[540:640],CAF_ID=f30[640:648],SIG=rsig,BHMI=f30[0:120])
EEP={"HMI":"/dev/eeprom/Coding/Cod_Master/HMI","ExBox":"/dev/eeprom/Coding/Cod_Master/ExBox","Audio_System":"/dev/eeprom/Coding/Cod_Master/Audio_System","Telefon_Telematik_Online":"/dev/eeprom/Coding/Cod_Master/Telefon_Telematik_Online","System_Adjustment":"/dev/eeprom/Coding/Cod_Master/System_Adjustment","APIX":"/dev/eeprom/Coding/Cod_Master/APIX","CAF_ID":"/dev/eeprom/Coding/Cod_Master/CAF_ID","SIG":"/dev/eeprom/Coding/Signature","BHMI":"/dev/eeprom/Coding/Cod_Backup/HMI"}
def build(img):
    d=str(img)+".d"; shutil.rmtree(d,ignore_errors=True); os.makedirs(d+"/tmplib"); os.makedirs(d+"/stage")
    u=d+"/menurun"; os.makedirs(u+"/CFW"); os.makedirs(u+"/key/MFI"); os.makedirs(u+"/BACKUP"); (Path(u)/"BACKUP/.keep").write_bytes(b"")
    (Path(u)/"CFW/remotehmi_writer").write_bytes((REPO/"out/remotehmi_writer").read_bytes()); (Path(u)/"CFW/fsprobe_write.marker").write_bytes(b"1\n")
    (Path(u)/"key/MFI/identity.pk8").write_bytes((REPO/"key/MFI/identity.pk8").read_bytes()); (Path(u)/"key/MFI/certificate.p7b").write_bytes((REPO/"key/MFI/certificate.p7b").read_bytes())
    (Path(d)/"tmplib/dxmenu").write_bytes((REPO/"out/dxmenu").read_bytes()); (Path(d)/"tmplib/e2pdump").write_bytes((MAT/"e2pdump").read_bytes())
    (Path(d)/"tmplib/libgf.so.1").write_bytes((LIBS/"libgf.so.1").read_bytes()); (Path(d)/"tmplib/libproject_qnxapp_collect_srvlayermanager_client.so").write_bytes((LIBS/"libproject_qnxapp_collect_srvlayermanager_client.so").read_bytes())
    for k,v in B.items(): (Path(d)/"stage"/k).write_bytes(bytes(v))
    subprocess.run([sys.executable,"-I",str(MKFAT),d,str(img)],check=True,stdout=subprocess.DEVNULL)
vm=cicvm.VM("menuc5")
def g(c,t=40):
    try: return vm.sh(c,t)[0]
    except Exception as ex: return "ERR:%s"%ex
def hmi_b19(dump):
    m=re.search(r"D0\s+\d+\s+([0-9a-f]+)",dump)
    return int(m.group(1)[38:40],16) if m else None
def run_case(answer_yes, mnt):
    u="%s/menurun"%mnt
    for k in EEP: g("cp %s/stage/%s %s"%(mnt,k,EEP[k]))   # re-stage vert propre
    g("sync; rm -f /tmp/DXMENU.TXT")
    holder={}
    def runmenu():
        holder['out']=g("cd /tmp; DXMENU_HEADLESS=1 DXMENU_LOG=/tmp CIC_USB_DIR=%s LD_LIBRARY_PATH=/tmp /tmp/dxmenu 300 40 2>&1"%u, 80)
    th=threading.Thread(target=runmenu); th.start()
    time.sleep(5)
    vm.knob.rotate(6); time.sleep(2.0)                       # nav -> APPLY (sel=6)
    vm.knob.key(8,True); time.sleep(0.25); vm.knob.key(8,False)  # push APPLY -> S_CONFIRM
    time.sleep(2.5)
    if answer_yes:
        vm.knob.rotate(1); time.sleep(1.5)                   # tourner -> OUI
    vm.knob.key(8,True); time.sleep(0.25); vm.knob.key(8,False)  # push (OUI si tourne, sinon defaut NON)
    th.join(70)
    log=g("cat /tmp/DXMENU.TXT 2>/dev/null"); dump=g("/tmp/e2pdump")
    return log, dump
try:
    vm.snap("read", fastmatrix.READY.as_posix()); vm.shell(); vm.knob.announce()
    img=vm.dir/"c5.img"; build(img); mnt=vm.stick(img)
    for b in ("dxmenu","e2pdump"): g("cp %s/tmplib/%s /tmp/%s; chmod 755 /tmp/%s"%(mnt,b,b,b))
    g("cp %s/tmplib/libgf.so.1 /tmp/; cp %s/tmplib/libproject_qnxapp_collect_srvlayermanager_client.so /tmp/"%(mnt,mnt))
    results=[]
    # --- 5-NON d'abord (etat vert, doit rester vert) ---
    log,dump=run_case(False,mnt)
    res=re.search(r"result=(-?\d+)\s+writer_rc=(-?\d+)",log); b19=hmi_b19(dump)
    wrote="writer rc=" in log
    ok_non = (not wrote) and b19==0x44 and (res is None or res.group(1)!="10")
    results.append(("5-NON (pas d'ecriture sans OUI)", ok_non, "writer_spawn=%s b19=0x%02x result=%s"%(wrote,b19 or 0,res.group(1) if res else "?")))
    # --- 5-OUI (doit ecrire) ---
    log,dump=run_case(True,mnt)
    res=re.search(r"result=(-?\d+)\s+writer_rc=(-?\d+)",log); b19=hmi_b19(dump)
    ok_oui = res is not None and res.group(1)=="10" and res.group(2)=="0" and b19==0xcc
    results.append(("5-OUI (nav->APPLY->OUI->ecrit)", ok_oui, "result=%s writer_rc=%s b19=0x%02x"%(res.group(1) if res else "?",res.group(2) if res else "?",b19 or 0)))
    print("\n===== CASE 5 (menu iDrive headless) =====")
    allok=True
    for name,ok,info in results:
        allok=allok and ok; print("  [%s] %-34s %s"%("PASS" if ok else "FAIL",name,info))
    print("===== %s ====="%("8/8 equivalent : CASE 5 PASS" if allok else "CASE 5 FAIL"))
finally: vm.stop()
