#!/usr/bin/env python3
"""The two diagrams of the documentation of vibestrings.lib, docs/images/vibestrings-{model,library}.svg, in the style of
those of faust-violin and Faust VibeOrgan."""
import re
from html import escape
from pathlib import Path

DOCS = Path(__file__).resolve().parents[1] / 'docs/images'
STYLE = '''  <style>
    text { fill: #24292f; font-size: 13px }
    .bt { font-size: 16px; font-weight: bold }
    .t { font-size: 14.5px; font-weight: bold }
    .rate { fill: #57606a; font-style: italic }
    .l { fill: #57606a; font-size: 12px }
    .k, .f { font-family: Menlo, Consolas, monospace; font-size: 11.5px }
    .k { fill: #b0440a; font-weight: bold }
    .f { fill: #57606a }
    .b1 { fill: #fdf0e2 } .b2 { fill: #e6eff9 } .b3 { fill: #e9f4e6 } .b4 { fill: #f0ebf7 } .b5 { fill: #f3f1ea }
    .box { fill: #ffffff; stroke: #6e7781; stroke-width: 1.2 }
    .key { stroke: #24292f; stroke-width: 2.2 }
    .s { fill: none; stroke: #24292f; stroke-width: 1.8 }
    .c { fill: none; stroke: #b0440a; stroke-width: 1.6; stroke-dasharray: 5 4 }
  </style>
  <defs>
    <marker id="s" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="9" markerHeight="9" markerUnits="userSpaceOnUse" orient="auto"><path d="M0 0 L10 5 L0 10 z" fill="#24292f"/></marker>
    <marker id="c" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="9" markerHeight="9" markerUnits="userSpaceOnUse" orient="auto"><path d="M0 0 L10 5 L0 10 z" fill="#b0440a"/></marker>
  </defs>'''


class Drawing:
    def __init__(self, height, title, desc):
        self.out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 {height}" font-family="Helvetica, Arial, sans-serif" '
                    'role="img" aria-labelledby="title desc">', f'  <title id="title">{title}</title>', f'  <desc id="desc">{desc}</desc>', STYLE,
                    f'  <rect width="1000" height="{height}" fill="#ffffff"/>']
        self.head, self.bands = len(self.out), []   # the bands are drawn first, under the arrows

    def text(self, x, y, s, cls, anchor='middle'):
        self.out.append(f'  <text x="{x}" y="{y}" class="{cls}" text-anchor="{anchor}">{escape(s)}</text>')

    def band(self, y, h, n, title, rate=''):
        self.bands.append(f'  <rect x="10" y="{y}" width="980" height="{h}" rx="10" class="b{n}"/>')
        self.text(34, y + 24, title, 'bt', 'start')
        self.text(974, y + 24, rate, 'rate', 'end') if rate else None

    def box(self, x, y, w, h, title, *lines, key=False):
        """A line is plain text, k:parameters or f:names of the library."""
        self.out.append(f'  <rect x="{x}" y="{y}" width="{w}" height="{h}" rx="7" class="box{" key" if key else ""}"/>')
        at = y + h / 2 - (len(lines) * 17) / 2 + 5
        self.text(x + w / 2, at, title, 't')
        for i, line in enumerate(lines):
            m = re.match(r'([kf]):(.*)', line)
            self.text(x + w / 2, at + 18 + 17 * i, m[2] if m else line, m[1] if m else 'd')

    def arrow(self, *points, kind='s', head=True):
        d = 'M' + ' L'.join(f'{x} {y}' for x, y in points)
        self.out.append(f'  <path d="{d}" class="{kind}"' + (f' marker-end="url(#{kind})"' if head else '') + '/>')

    def dot(self, x, y, kind='s'):
        self.out.append(f'  <circle cx="{x}" cy="{y}" r="3.2" fill="{"#24292f" if kind == "s" else "#b0440a"}"/>')

    def sign(self, x, y, s):
        self.out.append(f'  <circle cx="{x}" cy="{y}" r="10" class="box"/>')
        self.text(x, y + 5, s, 't')

    def save(self, name):
        (DOCS / name).write_text('\n'.join(self.out[:self.head] + self.bands + self.out[self.head:]) + '\n</svg>\n')


def model():
    d = Drawing(1026, 'The structure of the physical model of vibestrings.lib',
                'The hands choose a stop, pluck or bow. A string is two delay lines, between the nut and the contact point and between this point and the '
                'bridge, on two axes; dispersion and losses are at the nut. A finger, a pick or a bow pushes the string at the contact point; the energy '
                'of the string raises its pitch. The bridge joins all the strings and the modes of the body, whose sum is the sound. On an electric guitar, '
                'pickups hear the speed of the strings, and the circuit goes to the cable. The plugin and the page add a hall.')
    d.band(10, 144, 1, 'Hands', 'control C · keyPlucks, bowedPlayer, or a host')
    d.box(34, 46, 210, 94, 'Left hand', 'the stop: a set of numbers', 'k:tuning, reach, step', 'k:bends, cents')
    d.box(274, 46, 210, 94, 'Right hand', 'how it plucks', 'k:pluck_force, pluck_law', 'k:pluck_slip, pluck_angle')
    d.box(514, 46, 210, 94, 'Bow arm', 'strokes and turns', 'k:bow_speed, bow_force', 'k:bow_place, bow_longest')
    d.box(754, 46, 220, 94, 'Light finger', 'on a node: a harmonic', 'f:C.touch, C.touch_place')

    d.band(176, 318, 2, 'A string')
    d.text(160, 200, 'audio rate · 4 to 6, two axes', 'rate', 'start')
    d.box(34, 216, 170, 96, 'Nut', 'the end of the string', 'sends the wave back', key=False)
    d.box(34, 366, 170, 106, 'Filters', 'dispersion: all-passes', 'losses: a FIR', 'k:sections, taps', 'k:coefficients')
    d.box(244, 216, 130, 96, 'Nut side', 'two delay lines,', 'one each way', 'k:size')
    d.box(420, 216, 262, 116, 'Contact point', 'the finger or the pick slips off,', 'Newton steps on F = K dᵖ (1 + h d′);', 'or the hairs of the bow stick and slip', 'k:impedance', key=True)
    d.box(420, 366, 262, 106, 'Under the bow', 'groups of hairs, warm rosin, twist', 'k:groups, hair, hair_stiffness', 'k:friction, heat', key=True)
    d.box(728, 216, 130, 96, 'Bridge side', 'two delay lines,', 'one each way', 'k:size')
    d.box(728, 366, 246, 106, 'Tension', 'the energy of the last period', 'makes the string shorter:', 'the pitch rises with the level', 'k:window')
    d.arrow((139, 140), (139, 216), kind='c')
    d.arrow((379, 140), (379, 190), (490, 190), (490, 216), kind='c')
    d.arrow((619, 140), (619, 216), kind='c')
    d.arrow((864, 140), (864, 180), (793, 180), (793, 216), kind='c')
    d.arrow((374, 246), (420, 246))
    d.arrow((420, 286), (374, 286))
    d.arrow((244, 286), (204, 286))
    d.arrow((119, 312), (119, 366))
    d.arrow((204, 419), (309, 419), (309, 312))
    d.arrow((682, 246), (728, 246))
    d.arrow((728, 286), (682, 286))
    d.arrow((551, 332), (551, 366), head=False)
    d.arrow((793, 312), (793, 366))
    d.text(803, 344, 'energy', 'l', 'start')
    d.arrow((728, 419), (705, 419), (705, 350), (340, 350), (340, 312), kind='c')
    d.text(400, 344, 'length', 'l')
    d.arrow((858, 246), (990, 246), (990, 506), (300, 506), (300, 552))

    d.band(516, 146, 3, 'Bridge and body')
    d.text(34, 566, 'audio rate', 'rate', 'start')
    d.text(34, 584, 'bodyModes', 'f', 'start')
    d.box(180, 552, 250, 96, 'Bridge', 'one linear system, no delay:', 'forces and speeds in 1 to 3 directions', 'k:bridge, directions', key=True)
    d.box(520, 552, 240, 96, 'Modes of the body', '4 to 749 resonances', 'k:modal, bodies (mute)')
    d.box(850, 552, 124, 96, 'Sound', 'Pa at 1 m', 'k:gain')
    d.arrow((430, 584), (520, 584))
    d.arrow((520, 620), (430, 620))
    d.text(475, 577, 'force', 'l')
    d.text(475, 637, 'speed', 'l')
    d.arrow((760, 600), (850, 600))
    d.text(805, 593, 'pressure', 'l')
    d.arrow((400, 552), (400, 528), (984, 528), (984, 282), (858, 282))
    d.text(690, 544, 'the bridge moves the end of every string: they all ring', 'l')

    d.band(684, 146, 4, 'Electric guitar', 'audio rate · pickupFlux, guitarCircuit')
    d.box(180, 720, 250, 96, 'Pickups', 'the slope of the field × the speed,', 'over the length of the magnet', 'k:coil_law, coil_weight', key=True)
    d.box(520, 720, 240, 96, 'Circuit', 'coils, pots, capacitor, cable:', 'wave digital elements', 'k:coil_…, volume_pot, tone_pot')
    d.box(850, 720, 124, 96, 'Cable', 'the sound of', 'the instrument')
    d.arrow((430, 768), (520, 768))
    d.text(475, 761, 'voltage', 'l')
    d.arrow((760, 768), (850, 768))
    d.arrow((258, 312), (258, 340), (16, 340), (16, 768), (180, 768))
    d.text(26, 761, 'speed of the string', 'l', 'start')

    d.band(852, 122, 5, 'Hall', 'the plugin and the page only, 48 kHz')
    d.box(180, 888, 250, 74, 'Room', 'of Faust VibeReverb', 'f:dsp/room.dsp, roomreverb.lib')
    d.box(520, 888, 240, 74, 'Microphones', 'seven arrays, four halls')
    d.box(850, 888, 124, 74, 'Stereo')
    d.arrow((430, 925), (520, 925))
    d.arrow((760, 925), (850, 925))
    d.arrow((974, 600), (984, 600), (984, 838), (150, 838), (150, 925), (180, 925))
    d.arrow((912, 816), (912, 838), head=False)
    d.dot(912, 838)

    y = 1006
    d.text(34, y, 'coil_law', 'k', 'start')
    d.text(100, y, 'number of the instrument I', 'd', 'start')
    d.text(300, y, 'C.touch', 'f', 'start')
    d.text(360, y, 'name in the library, or file', 'd', 'start')
    d.arrow((570, y - 4), (606, y - 4))
    d.text(614, y, 'sound', 'd', 'start')
    d.arrow((690, y - 4), (726, y - 4), kind='c')
    d.text(734, y, 'control', 'd', 'start')
    d.save('vibestrings-model.svg')


def library():
    d = Drawing(700, 'The functions and the files of vibestrings.lib',
                'violin.dsp and the other instruments call bowed_ui, plucked_ui or electric_ui, which add controls to bowedPlayer, pluckedPlayer and '
                'electricPlayer; these play bowed, plucked and electric with the gestures of a key. The programs of the plugin and of the page call bowed, '
                'plucked and electric with the controls of host.lib. All of them share bodyModes; electric adds pickupFlux and guitarCircuit. The numbers '
                'of an instrument are in a library of their own.')
    d.band(10, 98, 1, 'Programs')
    d.box(34, 42, 570, 54, 'Sixteen instruments to play', 'f:violin.dsp, violin_pizz.dsp … fretless_bass.dsp')
    d.box(640, 42, 334, 54, 'Plugin and web page', 'f:violin_host.dsp …, room.dsp')
    d.band(134, 176, 2, 'Instruments to play')
    d.box(34, 170, 170, 50, 'bowed_ui', 'its controls')
    d.box(234, 170, 170, 50, 'plucked_ui', 'its controls')
    d.box(434, 170, 170, 50, 'electric_ui', 'its controls')
    d.box(34, 246, 170, 50, 'bowedPlayer', 'f:key, velocity, gate …')
    d.box(234, 246, 170, 50, 'pluckedPlayer', 'f:key, velocity, gate …')
    d.box(434, 246, 170, 50, 'electricPlayer', 'f:key, velocity, gate …')
    d.box(820, 246, 154, 50, 'keyPlucks', 'of pluckedPlayer too')
    d.box(640, 170, 140, 50, 'softEnd', 'of the three')
    for x in (192, 319, 519):
        d.arrow((x, 96), (x, 170))
        d.arrow((x, 220), (x, 246))
    d.arrow((604, 195), (640, 195))
    d.arrow((604, 271), (820, 271))
    d.band(336, 98, 3, 'Strings and bodies')
    d.box(34, 368, 170, 54, 'bowed', 'I, C', key=True)
    d.box(234, 368, 170, 54, 'plucked', 'I, C', key=True)
    d.box(434, 368, 170, 54, 'electric', 'I, C, K; or on fretboard', key=True)
    d.box(800, 368, 174, 54, 'C and K of a host', 'f:host.lib')
    for x in (192, 319, 519):
        d.arrow((x, 296), (x, 368))
    d.arrow((434, 395), (404, 395))
    d.arrow((800, 96), (800, 320), (690, 320), (690, 388), (604, 388))
    d.arrow((800, 408), (604, 408), kind='c')
    d.text(702, 426, 'and to bowed and plucked', 'l')
    d.band(460, 98, 4, 'Parts')
    d.box(34, 492, 370, 54, 'bodyModes', 'the modes of the body')
    d.box(434, 492, 260, 54, 'pickupFlux', 'the voltage of a coil')
    d.box(724, 492, 250, 54, 'guitarCircuit', 'pots, tone, cable')
    d.arrow((192, 422), (192, 492))
    d.arrow((319, 422), (319, 492))
    d.arrow((484, 422), (484, 492))
    d.arrow((564, 422), (564, 442), (849, 442), (849, 492))
    d.band(584, 74, 5, 'Data')
    d.box(180, 594, 794, 54, 'The numbers I of each instrument, for one sample rate', 'f:violin.lib, violin_pizz.lib … fretless_bass.lib')
    d.arrow((34, 682), (70, 682))
    d.text(78, 686, 'calls', 'd', 'start')
    d.arrow((150, 682), (186, 682), kind='c')
    d.text(194, 686, 'controls, given as a parameter', 'd', 'start')
    d.save('vibestrings-library.svg')


model()
library()
