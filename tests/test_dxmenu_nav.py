#!/usr/bin/env python3
"""
test_dxmenu_nav.py - test OFFLINE de la machine a etats de dxmenu.c (v2).
Replique les regles de la boucle (rotation, appui, confirmation), sans VM ni molette.
Lancer : python -I test_dxmenu_nav.py   (sortie 0 si ALL PASS, 1 sinon)
"""
import sys
NOPT = 6
APPLY, RESTORE, REMOVE, INSTALL, CANCEL = range(NOPT, NOPT + 5)

class Menu:
    def __init__(s, carplay: bool = False, *, eligible: bool = False) -> None:
        s.row = [*range(NOPT), APPLY, RESTORE]
        if carplay:
            s.row.append(REMOVE)
            if eligible:
                s.row.append(INSTALL)
        s.row.append(CANCEL)
        s.sel = 0; s.want = [1] * NOPT; s.state = 'MENU'; s.yes = False; s.act = None; s.out = None; s.note = False
    def turn(s, d):
        if s.state == 'MENU': s.sel = max(0, min(len(s.row) - 1, s.sel + d)); s.note = False
        elif s.state in ('CYCLE', 'CONFIRM'): s.yes = d > 0
    def push(s):
        if s.state == 'CYCLE':
            s.state = 'CONFIRM' if s.yes else 'MENU'
            s.yes = False
        elif s.state == 'CONFIRM':
            if s.yes: s.state, s.out = 'DONE', s.act
            else: s.state = 'MENU'
        elif s.state == 'MENU':
            k = s.row[s.sel]
            if k < NOPT: s.want[k] ^= 1
            elif k == CANCEL: s.state, s.out = 'DONE', None
            elif k == APPLY and not all(s.want): s.note = True
            else: s.act, s.yes, s.state = k, False, 'CYCLE' if k == INSTALL else 'CONFIRM'

def turn_delta(pos, last):
    """16-bit absolute position -> signed detents; a jump of more than 20 is dropped"""
    d = (pos - last) & 0xffff; d -= 0x10000 if d & 0x8000 else 0
    return d if -20 <= d <= 20 else 0

def is_push(v): return v[0] == 1 and v[2] == 0x1e and bool(v[3] & 1)

def main():
    fails = []
    def chk(c, m):
        print(("  OK  " if c else "  FAIL") + " " + m)
        if not c: fails.append(m)
    def go(m, *ev):
        for e in ev: m.push() if e == 'p' else m.turn(e)
        return m
    chk(go(Menu(), 6, 'p').state == 'CONFIRM', "APPLY ouvre la confirmation, n'ecrit pas")
    chk(go(Menu(), 6, 'p', 'p').state == 'MENU', "2e appui sans tourner = NON (defaut)")
    chk(go(Menu(), 6, 'p', 1, 'p').out == APPLY, "OUI explicite -> ecriture")
    chk(go(Menu(), 6, 'p', 1, -1, 'p').out is None, "OUI puis retour sur NON -> rien")
    chk(go(Menu(), 7, 'p', 1, 'p').out == RESTORE, "RESTORE + OUI -> revert")
    m = go(Menu(), 8, 'p'); chk(m.state == 'DONE' and m.out is None, "CANCEL")
    chk(go(Menu(), 50).sel == 8 and go(Menu(), 3, -50).sel == 0, "butees haut/bas, pas de bouclage")
    for option in range(6):
        m = go(Menu(), option, 'p', 6-option, 'p')
        chk(m.state == 'MENU' and m.note and m.want[option] == 0, f"option {option} OFF -> APPLY refuse")
        m = go(Menu(), option, 'p', 'p', 6-option, 'p')
        chk(m.state == 'CONFIRM', f"option {option} remise ON -> APPLY accepte")
    chk(go(Menu(True), 8, 'p', 1, 'p').out == REMOVE, "variante CarPlay : REMOVE CARPLAY")
    m = go(Menu(True), 9, 'p'); chk(m.state == 'DONE' and m.out is None, "variante CarPlay : CANCEL")
    chk(INSTALL not in Menu(eligible=True).row, "sans CarPlay : installation absente")
    m = go(Menu(True, eligible=True), 9, 'p', 'p')
    chk(m.state == 'MENU' and m.out is None, "cycle de contact : NON par defaut")
    go(m, 'p', 1, 'p', 'p')
    chk(m.state == 'MENU' and m.out is None, "installation : NON apres cycle confirme")
    go(m, 'p', 1, 'p', 1, 'p')
    chk(m.out == INSTALL, "cycle et installation confirmes separement")
    chk(go(Menu(True, eligible=True), 6, 'p', 1, 'p').out == APPLY, "APPLY reste un codage seul")
    chk(go(Menu(True, eligible=True), 10, 'p').state == 'DONE', "CANCEL apres INSTALL")
    chk(turn_delta(0x1001, 0x1000) == 1 and turn_delta(0xffff, 0) == -1 and turn_delta(0, 0xffff) == 1, "position 16 bits, passage par zero")
    chk(turn_delta(0x2000, 0x1000) == 0, "saut aberrant ignore")
    chk(is_push((1, 0, 0x1e, 1)) and not is_push((1, 0, 0, 1)) and not is_push((1, 1, 0x1d, 0)) and not is_push((0, 0, 0x1e, 1)), "appui molette seul : ni MENU, ni inclinaison, ni relachement")
    print("\nRESULT:", "ALL PASS" if not fails else "%d FAIL" % len(fails))
    return 0 if not fails else 1

if __name__ == "__main__":
    sys.exit(main())
