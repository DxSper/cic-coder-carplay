# -*- coding: utf-8 -*-
"""Pannes materielles sur `remotehmi_writer write-signed` (libfault.so), puis reprise. exit 0/1.
Exige pour chaque panne : la panne a VRAIMENT eu lieu, le rc dit la verite sur l'etat EEPROM,
et `revert` rend l'etat d'origine, directement ou apres une relance de write-signed.
Coupure = SIGKILL du writer. Ce n'est PAS une coupure de courant : la NOR et le driver survivent."""
import re, sys
import bench_ci_gate as t, cicvm, fastmatrix
t.FAULTLIB=t.ACC/"libfault.so"      # tools/bench/faultlib.c (ajoute FAULT_FLUSHONCE)

DEJA=2      # VERDICT_DEJA_CODE (src/verdict.h)
S=dict(D0=bytes(t.B["HMI"]),D1=t.rsig,D2=bytes(t.B["HMI"])); C=dict(D0=bytes(t.hmi_target),D1=t.modsig,D2=bytes(t.hmi_target))
def lab(d):
    if not t.full(d): return "ILLISIBLE"
    return "/".join("orig" if d[k]==S[k] else "code" if d[k]==C[k] else "PARTIEL" for k in ("D0","D1","D2"))
ORIG,CODE="orig/orig/orig","code/code/code"
# put_block fait 3 essais par bloc : un flush refuse une fois apres ecriture est absorbe (0), trois de suite -> rollback (4)
# rc attendu, fixe par le dev du writer (msg_5d7e39fba40d) ; flush en panne definitive : le rollback ne peut pas aboutir -> 5
EXPECT={"FAULT_EINTR=2":0,"FAULT_EINTR=100000":4,"FAULT_SHORT=40":4,**{"FAULT_FLUSHONCE=%d"%n:1 if n<4 else 0 for n in range(1,7)},**{"FAULT_FLUSHONCE=%d FAULT_FLUSHLEN=3"%n:4 for n in (4,5,6)},**{"FAULT_FLUSH=%d"%n:1 if n<4 else 5 for n in range(1,7)}}
FAULTS=["FAULT_EINTR=2","FAULT_EINTR=100000","FAULT_SHORT=40"]+["FAULT_FLUSHONCE=%d"%n for n in range(1,7)]+["FAULT_FLUSHONCE=%d FAULT_FLUSHLEN=3"%n for n in (4,5,6)]+["FAULT_FLUSH=%d"%n for n in range(1,7)]+["FAULT_KILL=%d%s"%(n,k) for n in (1,2,3) for k in ("",":40",":1000")]
FIRED={"EINTR":"[faultlib] EINTR","SHORT":"ecriture","FLUSH":"[faultlib] flush refused","FLUSHONCE":"[faultlib] flush refused","KILL":"[faultlib] SIGKILL"}

if __name__=="__main__":
    bad=n=0; vm=t.vm=cicvm.VM("faults")
    try:
        vm.snap("read",fastmatrix.READY.as_posix()); vm.shell()
        img=vm.dir/"f.img"; t.build_stick(img); mnt=vm.stick(img)
        for a,b in (("remotehmi_writer","rhw"),("e2pdump","e2pd"),("libfault.so","libfault.so")): t.gg("cp %s/CFW/%s /tmp/%s; chmod 755 /tmp/%s"%(mnt,a,b,b))
        u=t.new_usb(mnt,"pos")
        print("etats = HMI/Signature/miroir")
        for f,again in [(f,a) for f in FAULTS for a in ((0,1) if "KILL" in f else (0,))]:
            n+=1; kind=f[6:].split("=")[0]
            t.gg("rm -rf %s/BACKUP/*"%u); t.stage(mnt); t.gg("rm -f /tmp/fault_killed"); s0=lab(t.e2pdump(u))
            rc,log=t.run_writer(u,"write-signed",preload="/tmp/libfault.so",faultenv=f); s1=lab(t.e2pdump(u))
            why=[]
            if s0!=ORIG: why.append("depart faux")
            if FIRED[kind] not in log: why.append("panne non declenchee")
            truth={0:s1==CODE,1:s1==ORIG,4:s1==ORIG,5:"[faultlib] flush refused" in log or s1 not in (ORIG,CODE),137:kind=="KILL"}
            if not truth.get(rc,False): why.append("rc=%s ne correspond pas a l'etat"%rc)
            if rc!=EXPECT.get(f,137): why.append("rc attendu %d"%EXPECT.get(f,137))
            r1="-"; s2=s1
            if again and s1 not in (ORIG,CODE):
                r1,l1=t.run_writer(u,"write-signed"); s2=lab(t.e2pdump(u))
                if s1.startswith("code/code/"):          # paire codee coherente, miroir ancien ou partiel : a reparer
                    if r1!=0 or s2!=CODE or "miroir repare" not in l1: why.append("miroir non repare (attendu rc=0)")
                elif r1!=2 or s2!=s1: why.append("relance sur melange : attendu rc=2 sans ecriture")
            r2,l2=t.run_writer(u,"revert"); s3=lab(t.e2pdump(u))
            if r2!=0 or s3!=ORIG: why.append("revert ne restaure pas")
            bad+=bool(why)
            print("[%s] %-15s %-8s rc=%-4s %-22s relance rc=%-2s %-22s revert rc=%s %s %s"%("FAIL" if why else "PASS",f,"+relance" if again else "",rc,s1,r1,s2,r2,s3," ; ".join(why)))
            if why: print("   revert:",[x for x in l2.splitlines() if re.match(r"[2356]\.",x)])
        # sans aucune panne : le retour a l'origine doit survivre a un lancement de trop
        for name,seq in (("coder, revert",["write-signed","revert"]),("coder, relancer, revert",["write-signed","write-signed","revert"]),
                         ("coder, plan, revert",["write-signed","plan","revert"]),("coder, revert, revert",["write-signed","revert","revert"])):
            t.gg("rm -rf %s/BACKUP/*"%u); t.stage(mnt); rcs=[]
            for m in seq: rcs.append(t.run_writer(u,m)[0]); t.gg("sleep 1")
            st=lab(t.e2pdump(u)); ok=st==ORIG and rcs[0]==0; n+=1; bad+=not ok
            print("[%s] sans panne : %-24s rc=%s etat final %s"%("PASS" if ok else "FAIL",name,rcs,st))
        def report(name,ok,info):
            global n,bad
            n+=1; bad+=not ok; print("[%s] %-42s %s"%("PASS" if ok else "FAIL",name,info))
        # revert lui-meme coupe, puis relance
        for f in ("1:40","2","2:40","3","3:40"):
            t.gg("rm -rf %s/BACKUP/*"%u); t.stage(mnt); t.gg("rm -f /tmp/fault_killed"); r0,_=t.run_writer(u,"write-signed")
            r1,l1=t.run_writer(u,"revert",preload="/tmp/libfault.so",faultenv="FAULT_KILL="+f); s1=lab(t.e2pdump(u))
            r2,_=t.run_writer(u,"revert"); s2=lab(t.e2pdump(u))
            report("revert coupe (KILL=%s), revert"%f,r0==0 and FIRED["KILL"] in l1 and s1!=ORIG and r2==0 and s2==ORIG,"%s puis rc=%s %s"%(s1,r2,s2))
        # aucune sauvegarde d'origine : refuser, ne rien ecrire
        t.gg("rm -rf %s/BACKUP/*"%u); t.stage(mnt,{"HMI":"HMI_TARGET","BHMI":"HMI_TARGET","SIG":"SIG_MOD"})
        for i in (1,2):
            r,_=t.run_writer(u,"revert"); st=lab(t.e2pdump(u)); report("revert sans origine connue, essai %d"%i,r==2 and st==CODE,"rc=%s %s"%(r,st))
        # la meme chose par le menu : ligne RESTORE ORIGINAL CODING
        for a,b in (("dxmenu","dxmenu"),("libgf.so.1","libgf.so.1"),("libproject_qnxapp_collect_srvlayermanager_client.so","libproject_qnxapp_collect_srvlayermanager_client.so")): t.gg("cp %s/CFW/%s /tmp/%s; chmod 755 /tmp/%s"%(mnt,a,b,b))
        # READY restaure déjà la molette ; ne pas relancer son enregistrement.
        um="%s/run_menu"%mnt
        for again in (0,1):
            t.gg("rm -rf %s/BACKUP/*"%um); t.stage(mnt)
            t.gg("cp %s/CFW/remotehmi_writer /tmp/rhw; chmod 755 /tmp/rhw"%mnt)      # dxmenu efface /tmp/rhw apres usage
            r0=[t.run_writer(um,"write-signed")[0] for _ in range(1+again)]; s1=lab(t.e2pdump(u))
            try: res=t.menu_restore(mnt,DEJA)
            except t.MenuStep as ex: res=str(ex)
            st=lab(t.e2pdump(u)); report("menu RESTORE apres codage"+(" + relance" if again else ""),s1==CODE and res==(11,0) and st==ORIG,"writer rc=%s menu=%s %s"%(r0,res,st))
        print("TOTAL: %d/%d PASS"%(n-bad,n))
    except BaseException:
        bad=1; raise
    finally: vm.stop()
    sys.exit(1 if bad else 0)
