#!/usr/bin/env python3
"""Make play scripts and play many of them: later missions and random play.

  play_make.py mission A9 15 [STEP]  scenario 9 of House Atreides, 15 minutes without an order,
                                     a frame every STEP seconds (60)
  play_make.py random A9 3 200       200 random actions there, seed 3
  play_make.py build A               mission 1 with the mouse until it is won, the question of the
                                     manual, the strategic map, mission 2
  play_make.py campaign A 7          campaign 6 won at once, and what comes until campaign 7 is played
  play_make.py sweep PROGRAM JOBS SPEC...
                                     plays without comparing sums and prints crashes and reports.
                                     SPEC: A9 (one hour), A9:3 (random, seed 3), all (66 missions),
                                     all:3 (random in all of them), a script file

All but the last write a script to standard output; play_check.py --record adds
its sums. build and campaign wait for states (until), not for a time, and give
the answer that is asked for, so that another timing does not break them. A later mission is reached by a changed save: INFO holds the number
of the scenario at 252 and of the campaign at 254, and Restart begins it.
"""
import concurrent.futures
import random
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import play_check  # noqa: E402

CREST=dict(A=(61,85),O=(157,100),H=(256,100))
def click8(): return ['click 61 150','wait 0.7']*8
def start(h, clock='1992-12-01 12:00:00'):
    return ['#! clock '+clock,'wait 13','key Escape','wait 4','click 125 154','wait 5','click %d %d'%CREST[h],'wait 4',*click8(),'wait 1','click 184 179','wait 5',*click8(),'click 200 181','wait 6']
def save(slot=82,name='s'): return ['click 142 8','wait 1','click 160 95','wait 1','click 168 %d'%slot,'wait 1','type '+name,'wait 0.5','click 76 134','wait 3']
def restart(): return ['click 142 8','wait 1','click 160 129','wait 1','click 60 109','wait 3',*click8(),'click 200 181','wait 5']
def quit(): return ['click 142 8','wait 1','click 112 165','wait 1','click 60 109','exit 10']
def mission(h,n,level,minutes,step=60,extra=()):
    L=start(h)+save()+quit()
    L+=['#! patch _SAVE000.DAT INFO 252 %04x'%int.from_bytes(n.to_bytes(2,'little'),'big'),'#! patch _SAVE000.DAT INFO 254 %04x'%int.from_bytes(level.to_bytes(2,'little'),'big'),'#! run']
    L+=['wait 13','key Escape','wait 6','click 125 172','wait 2','click 168 82','wait 5']+restart()+['frame # briefed']
    L+=list(extra)
    t=0
    while t<minutes*60:
        L+=['wait %d'%(step-6),'frame # m%d'%(t//60+1),'click 225 8','wait 2','click 61 150','wait 2','click 200 181','wait 2']; t+=step
    return L+['quit']


def level(n): return 0 if n==1 else 8 if n==22 else (n+1)//3
def monkey(name,seed,steps):
    h,n=name[0],int(name[1:]); r=random.Random('%s %d'%(name,seed))
    base=mission(h,n,level(n),0)[:-1]
    base[0]='#! clock 1992-%02d-%02d %02d:%02d:%02d'%(r.randint(1,12),r.randint(1,28),r.randint(0,23),r.randint(0,59),r.randint(0,59))
    L=base
    def click(x,y): L.append('click %d %d%s'%(x,y,' right' if r.random()<.03 else ''))
    def wait(a,b): L.append('wait %.2f'%r.uniform(a,b))
    kinds=dict(map=30,order=22,panel=16,build=14,place=8,radar=8,scroll=8,factory=8,tab=6,hint=6,mentat=2,options=3,save=1.2,load=1.2,restart=.25,house=.1,keys=4,wait=6,slider=1)
    for step in range(steps):
        k=r.choices(list(kinds),list(kinds.values()))[0]
        if k=='map': click(r.randint(0,239),r.randint(40,199))
        elif k=='order':
            click(r.randint(0,239),r.randint(40,199)); wait(.1,.5)
            if r.random()<.6: L.append('key '+r.choice('amrgdhs'))
            else: click(285,r.choice((77,86,95,104)))
            wait(.1,.5); click(r.randint(0,239),r.randint(40,199))
        elif k=='panel': click(r.randint(258,318),r.randint(42,125))
        elif k=='build': click(288,104); wait(.3,2); click(288,104)
        elif k=='place': click(288,104); wait(.3,1); [click(r.randint(0,239),r.randint(40,199)) for _ in range(3)]
        elif k=='radar': click(r.randint(256,319),r.randint(136,199))
        elif k=='scroll': L.extend(['key '+r.choice(('Up','Down','Left','Right','Home','End','Prior','Next'))]*r.randint(1,8))
        elif k=='factory':
            click(276,62); wait(1,2)
            for _ in range(r.randint(1,4)): click(*r.choice(((84,45),(84,68),(84,95),(84,125),(84,185),(84,195),(24,95),(24,75)))); wait(.2,1)
            click(220,r.choice((176,176,192)))
            wait(.5,1.5); click(220,192)
        elif k=='tab': L.append('key '+r.choice(('Tab','shift+Tab')))
        elif k=='hint': click(225,8); wait(.6,1); click(61,150); wait(.5,1); click(200,181)
        elif k=='mentat':
            click(60,8); wait(2,3)
            for _ in range(r.randint(1,5)): L.append('key '+r.choice(('Down','Up','Return','Next','Prior','space'))); wait(.3,2)
            L.append('key Escape'); wait(1,2); L.append('key Escape'); wait(1,2); L.append('key Escape')
        elif k=='options':
            click(142,8); wait(.8,1.5); click(160,112); wait(.8,1.5)
            for _ in range(r.randint(1,4)): click(208,r.choice((77,94,111,128,145))); wait(.1,.4)
            click(200,165); wait(.8,1.5); click(204,165)
        elif k=='save': L.extend(save(r.choice((82,99)),r.choice(('x','dune','q w e'))))
        elif k=='load': click(142,8); wait(1,1.5); click(160,78); wait(1,1.5); click(168,r.choice((82,99))); wait(2,3)
        elif k=='restart': L.extend(restart())
        elif k=='house':
            click(142,8); wait(1,1.5); click(160,146); wait(1,1.5); click(60,109); wait(2,3)
            click(*CREST[r.choice('AOH')]); L.extend(['wait 3',*click8(),'click 184 179','wait 3',*click8(),'click 200 181','wait 5'])
        elif k=='keys': L.append('key '+r.choice(('F1','F2','F3','F5','Escape','Return','space','p','o','F4','F6')))
        elif k=='slider': L.append('mouse %d %d'%(r.choice((0,319)),r.randint(0,199))); wait(.5,3)
        wait(.1,1.5) if k!='wait' else wait(3,30)
        if step%25==24: L.append('frame # s%d'%(step+1))
    return L+['quit']


HOUSE = dict(A='Atreides', O='Ordos', H='Harkonnen')
NO_HINTS = '#! hex OPTIONS.CFG 01000100020000000000'
# Where the slab, the windtrap, the yard (to select it again) and the refinery are clicked, and the region.
SITES = dict(A=((152, 112), (88, 112), (120, 112), (104, 144)), O=((136, 112), (136, 112), (104, 112), (104, 144)),
             H=((152, 128), (120, 96), (120, 128), (120, 160)))
REGION = dict(A=(110, 85), H=(95, 60), O=(218, 80))


def question():
    return [*click8(), 'until asked = 1 60', 'wait 2', 'frame # question', 'answer', 'wait 1', 'frame # answer',
            'key Return', 'until asked = 0 20', 'wait 6', *click8()]


def build(h):
    slab, trap, yard, refinery = SITES[h]
    L = ['# Mission 1 of house %s: a slab, a windtrap and a refinery built and placed with the mouse, then%s harvesting '
         'until the mission is won; the question of the manual, the strategic map, the second mission.'
         % (HOUSE[h], ' the harvester sent to the spice and' if h == 'O' else ''), NO_HINTS]
    L += start(h) + ['until mode >= 1 30', 'wait 1', 'frame # start']
    for item, name, (x, y), kind in ((45, 'slab', slab, 0), (68, 'trap', trap, 9), (68, 'refinery', refinery, 12)):
        L += ['click 276 62', 'until mode = 0 10', 'wait 2', 'click 84 %d' % item, 'wait 1', 'frame # choose_' + name,
              'click 220 176', 'until mode = 4 20', 'until ready8 = 0 20', 'until ready8 >= 1 300', 'wait 1', 'frame # ready_' + name,
              'click 288 104', 'until mode = 2 10', 'mouse %d %d' % (x, y), 'wait 1', 'frame # place_' + name,
              'click %d %d' % (x, y), 'until mode >= 3 10', 'wait 1']
        if kind:
            L += ['until built%d >= 1 5' % kind]
        L += ['frame # placed_' + name] + (['click %d %d' % yard, 'until mode = 4 5', 'wait 1'] if kind != 12 else [])
    L += ['until units16 >= 1 120']
    if h == 'O':                 # it finds no spice within 3 tiles by itself
        L += ['until seen16 >= 1 300', 'wait 2', 'unit 16', 'until mode = 3 5', 'wait 1', 'frame # harvester',
              'click 288 81', 'until mode = 1 5', 'wait 1', 'click 232 192', 'wait 1', 'frame # sent',
              'until seen16 = 0 300', 'until credits >= 700 300', 'frame # unloaded']
    else:
        L += ['until credits >= 600 600', 'frame # harvested']
    L += ['until mode = 0 900', 'wait 30', *click8(), 'wait 2', 'frame # won', 'click 200 181', 'until level = 1 20',
          'wait 5', 'frame # result', 'wait 20', 'frame # later', 'click 40 190', 'wait 5', 'frame # name', 'type Q',
          'wait 1', 'key Return', 'wait 5', 'frame # fame', 'click 217 185', 'wait 30', 'frame # regions',
          'click %d %d' % REGION[h], 'wait 8', 'frame # chosen', *question(), 'frame # briefing', 'click 200 181',
          'until mode >= 1 60', 'wait 1', 'frame # second', 'wait 60', 'frame # second_minute']
    return L + quit()


def campaign(h, number):
    """Won in the campaign before (numbered from 0), so that this one begins."""
    before = number - 1
    ini = ('tests/dune2/play_session/finale.ini' if h == 'A' else 'tests/native/dos/play/finale_%s.ini' % h)
    scene = number in (4, 8)
    L = ['# Campaign %d of house %s won at once through a changed save: results, %sthe strategic map, %sthe next briefing '
         'and mission.' % (number, HOUSE[h], 'the scene in between, ' if scene else '',
                           'the question of the manual, ' if number == 7 else ''),
         '#! file SCEN%s001.INI %s' % (h, ini)]
    L += start(h) + save() + quit()
    L += ['#! patch _SAVE000.DAT INFO 254 %02x00' % before,
          '#! patch _SAVE000.DAT INFO 252 %02x00' % (3 * before - 1 if number > 1 else 1),
          '#! patch _SAVE000.DAT INFO 264 F41A0000', '#! run', 'wait 13', 'key Escape', 'wait 6', 'click 125 172',
          'wait 2', 'click 168 82', 'until level = %d 10' % before, 'wait 15', 'click 42 190', 'wait 3', *click8(),
          'click 200 181', 'until level = %d 60' % number, 'wait 15', 'frame # result', 'click 40 190', 'wait 5',
          'type Leto', 'wait 1', 'key Return', 'wait 4', 'frame # fame', 'click 245 189']
    for k in range(1, 12 if scene else 5):
        L += ['wait 5', 'frame # after_%d' % (5 * k)]
    L += ['wait 20', 'frame # regions']
    for y in range(35, 140, 15):
        L += ['click %d %d' % (x, y) for x in range(15, 310, 20)] + ['wait 0.3']
    L += ['wait 10', 'frame # chosen', *(question() if number == 7 else click8()), 'frame # briefing', 'click 200 181',
          'until mode >= 1 60', 'wait 1', 'frame # next', 'wait 60', 'frame # minute', 'quit']
    return L


def write(spec):
    if spec.endswith('.script'):
        return Path(spec).read_text()
    name, _, seed = spec.partition(':')
    if seed:
        return '\n'.join(monkey(name, int(seed), 300))
    return '\n'.join(mission(name[0], int(name[1:]), level(int(name[1:])), 60))


def sweep(program, jobs, specs):
    specs = [house + str(n) + s[3:] if s[:3] == 'all' else s for s in specs
             for n, house in ([(n, h) for n in range(22, 0, -1) for h in 'AOH'] if s[:3] == 'all' else [(0, '')])]

    def one(spec):
        place = play_check.WORK / 'sweep' / Path(spec.replace(':', '-')).stem
        frames, problems = play_check.play(Path(program).resolve(), write(spec), place, True)
        return spec, frames, [p for p in problems if 'frames differ' not in p]
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for spec, frames, problems in pool.map(one, specs):
            bad += bool(problems)
            print('%s: %d frames, %d different %s' % (spec, len(frames), len({f[2] for f in frames}),
                                                      '; '.join(problems)), flush=True)
    print('%d runs, %d with a problem' % (len(specs), bad))
    return bool(bad)


if __name__ == '__main__':
    kind, *rest = sys.argv[1:] or ['help']
    if kind == 'mission':
        name = rest[0]
        print('\n'.join(['# Scenario %s of house %s through a changed save and Restart, %s minutes without an order.'
                         % (name[1:], name[0], rest[1]), '#! chance']
                        + mission(name[0], int(name[1:]), level(int(name[1:])), int(rest[1]), *map(int, rest[2:]))))
    elif kind == 'random':
        name = rest[0]
        print('\n'.join(['# Random clicks and keys in mission %s of house %s: play_make.py random %s.'
                         % (name[1:], name[0], ' '.join(rest)), '#! chance'] + monkey(name, int(rest[1]), int(rest[2]))))
    elif kind == 'build':
        print('\n'.join(build(rest[0])))
    elif kind == 'campaign':
        print('\n'.join(campaign(rest[0], int(rest[1]))))
    elif kind == 'sweep':
        sys.exit(sweep(rest[0], int(rest[1]), rest[2:]))
    else:
        sys.exit(__doc__)
