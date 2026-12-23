#!/usr/bin/env python3
"""Generate sundial_house.lumi.json - turning the house turns the day. The light stays where it is; the house, its garden
and its hours go round in it, so the shadow is the hand of a sundial and points at now (UI-57, UI-104).

SKY is the air and the ground at thirteen hours; COURSES and COLORS are the eight colours of each surface and the hours it
reaches them. A flat face has only the panel's 65,536 colours, and one step of red or blue alone is seen on a grey: the
colours were searched so that no step in a turn of half a degree a frame is over 3 (CIEDE2000), see NOTES.md.
`now` and `look` are added in every expression because a `binding` may not read its neighbour.
"""
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

AHEAD = "look+far*go"          # hours from now: the finger's turn, and the run to the hour a choice is about
PACE = "(turning?look*9000:g.uptime)"        # what moves by itself moves with the finger while the house is turned: one repaint, not two
HOUR = f"wrap(now+{AHEAD},24)"
DOZEN, PAIR = 12, ("centre", "half", "zenith", "middle", "horizon", "far", "near")      # pairs of air and ground to a hiding box; a pair's params
FIRST_LIGHT, LAST_LIGHT = 5.4, 19.45      # no shadow has an edge outside these; the moon throws the night's


# ---- colour ------------------------------------------------------------------------------------------------------------
def linear(color):
    return [c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4 for c in (int(color[i:i + 2], 16) / 255 for i in (1, 3, 5))]


def encoded(light):
    held = [min(max(v, 0), 1) for v in light]
    return "#" + "".join(f"{round(255 * (v * 12.92 if v <= .0031308 else 1.055 * v ** (1 / 2.4) - .055)):02X}" for v in held)


TO_CONES = ((.4122214708, .5363325363, .0514459929), (.2119034982, .6806995451, .1073969566), (.0883024619, .2817188376, .6299787005))
TO_LAB = ((.2104542553, .7936177850, -.0040720468), (1.9779984951, -2.4285922050, .4505937099), (.0259040371, .7827717662, -.8086757660))
FROM_LAB = ((1, .3963377774, .2158037573), (1, -.1055613458, -.0638541728), (1, -.0894841775, -1.2914855480))
FROM_CONES = ((4.0767416621, -3.3077115913, .2309699292), (-1.2684380046, 2.6097574011, -.3413193965), (-.0041960863, -.7034186147, 1.7076147010))


def times(matrix, vector):
    return [sum(a * b for a, b in zip(row, vector)) for row in matrix]


def oklab(color):
    return times(TO_LAB, [v ** (1 / 3) for v in times(TO_CONES, linear(color))])


def mix(first, second, share):
    """Between two colours as the eye sees it (OKLab)."""
    between = [a + (b - a) * share for a, b in zip(oklab(first), oklab(second))]
    return encoded(times(FROM_CONES, [v ** 3 for v in times(FROM_LAB, between)]))


SKY = [   # hour, air (zenith, middle, horizon), ground (far, near), the shadow on it
    (4.4, "#070D20", "#101C3A", "#243C62", "#1C3052", "#0A1530", "#0A1530"),
    (5.2, "#172A53", "#4C548A", "#D08C88", "#686A8B", "#272549", "#36406E"),
    (5.9, "#6A82B8", "#8173A1", "#FFC49E", "#C795A0", "#7573A1", "#8A7EA6"),
    (6.7, "#75A1D9", "#EBC7B9", "#FFE4B8", "#F7CDA1", "#C49995", "#9088B4"),
    (9.0, "#6CA8DC", "#B4D8EA", "#F6F2E4", "#F0EADC", "#DCD0BC", "#9DA4B8"),
    (13.0, "#589FDA", "#A8D2EA", "#F0F4EC", "#F0EFE4", "#E4DDCC", "#A3A9B4"),
    (16.0, "#68A0D8", "#C2D8E2", "#FCEACA", "#F9E6C2", "#E6C69C", "#9D98A4"),
    (17.5, "#7A8FCF", "#EDBDB4", "#FFD48C", "#F8C985", "#D29662", "#8A7490"),
    (18.5, "#6C7ABA", "#A86890", "#FFB46C", "#CA806E", "#A87078", "#7A5680"),
    (19.1, "#3850A0", "#604C8E", "#FF9C7C", "#A87090", "#4D4577", "#5E4C7E"),
    (19.8, "#1A2E6C", "#3E5498", "#C890A4", "#5C649C", "#24326C", "#2E3C78"),
    (20.6, "#0E1B48", "#213870", "#5272A4", "#304C82", "#142450", "#16264E"),
    (21.8, "#070D20", "#101C3A", "#243C62", "#1C3052", "#0A1530", "#0A1530"),
]
PARTS = (21, 13, 14, 14, 2, 6, 14, 12, 13, 10, 15, 8)      # steps from each of these hours to the next: no colour of the air or the ground moves by more than 2.8 (CIEDE2000)
SHADE_PARTS = (8, 12, 4, 7, 4, 6, 8, 6, 5, 6, 5, 5)      # and of the shadow on it


def steps(parts):
    return [(row[0] + (following[0] - row[0]) * step / count, [mix(a, b, step / count) for a, b in zip(row[1:], following[1:])])
            for row, following, count in zip(SKY, SKY[1:], parts) for step in range(count)]


# The five colours of the air and the ground at each step, six digits each. A ramp's ends are cut to 16 bits before it is dithered,
# so these are 16-bit colours already, near the line between SKY's hours, and none moves by more than 3 from one step to the next.
AIR = (
    ("081021080C21080C21081029081029081029101831101831101831101C39101C39101C39101C3910204210204210204210204210244A10244A182852"
     "182C52182C5218305A213863293C6B29417331497B39518442598C4A61944A65A5526DA55A71A56375AD6379B5637DB56B82BD6B86BD6B8ABD6B8EC6"
     "6B8EC67392C67396CE7396CE739ACE739AD6739ED6739ED673A2DE73A2D673A2D673A2D673A2D673A6DE73A6DE73A6DE73A6DE6BA6DE6BA6DE6BA6DE"
     "6BA6DE6BAADE6BAADE63A6DE5A9ED65A9ED65A9EDE639ED6639ED6639ED66BA2D66B9ED66B9ED66B9AD66B9AD66B9AD6739AD6739AD67396D67396D6"
     "7392CE7392CE7B92CE7B92CE7B8ECE7B8ECE7B8ACE738AC67386C67386C67386C67382C67382C66B7DBD6B7DBD6B7DBD6B79BD6B79BD6375B56371B5"
     "5A6DB55A69AD5265AD5265AD4A61AD4A5DA54259A54259A53955A539519C394D9C31499431458C29418C294184293C8421387B213473183073182C6B"
     "182C6B182C6B18286318286318286310245A10245A10245A102052102052102052102052101C4A101C4A101C4A081842101842101839081431081431"
     "081029080C21"),
    ("101C3918204210204218244A18244A18284A212C52212C5229305A29345A29345A313863313C63313C6B39417339417339457342497B424D7B4A5184"
     "4A51844A558C52558C52598C5A5D945A5D946361946361946B65946B659473699C736D9C7B719C8475A58479A58C7DA58C82A59486A59C8AA5A592AD"
     "AD96ADB59AADB59EADBDA2ADC6A6ADC6AAADCEAEADD6B6B5D6BAB5D6BEB5D6C3BDCEBEB5D6C7BDD6CBC6D6CFCED6D3D6CECFD6CED3DEC6CFDEBDCBDE"
     "BDCFDEB5CFDEB5D7E7ADD3E7A5CFE7ADD3E7ADD3E7B5D7E7BDD7E7B5CFDEBDCFDEBDCBDEC6CFDECED3DECECFD6D6D3D6D6CFD6D6CBCED6C7C6D6C3C6"
     "D6BEBDDEBEBDDEBAB5DEB6B5DEAEADDEAAADD6A2A5D69EA5D69AA5CE96A5CE92A5C68A9CBD869CBD829CB57D9CB57594AD7194A56D949C69949C6594"
     "9461948C5D8C84598C845D947B598C73558C7355946B518C634D8C634D8C5A4D8C5A4D8C5A51945251945251944A51944A519442519442519442559C"
     "395194395194394D8C394D8C31498C31498C31498431458429417B29417B29417B293C7B293C7321387321387321346B183063182C5A182852182852"
     "18244A102042"),
    ("213C63293C6331416339456B42496B4A4D6B5251735A557363597B6B5D7B73617B7B657B84697B8C6D7B94717B9C757BA5757BAD797BB57D7BBD8284"
     "C68684CE8A84D6928CD6968CDE9A8CDE9A8CDEA294E7A694E7AA94EFAE94EFB294F7BA9CF7BA9CF7BE9CFFC39CFFC39CFFCBA5FFCBA5FFCFA5FFCFA5"
     "FFD3ADFFD3ADFFD7ADFFD7ADFFDBADFFDFB5FFDFB5FFE3B5FFE3B5FFE7BDFFE7BDFFEBC6FFEBC6FFEBC6FFEFCEFFEBCEFFEFD6F7EBD6F7EBD6F7EFDE"
     "F7EFDEF7EFDEF7F3E7EFEFE7EFF3EFEFEFE7EFEBDEF7EFDEF7EBD6FFEFD6FFEBCEFFEBC6FFEBC6FFE7BDFFE7BDFFE3B5FFE3B5FFDFADFFDFA5FFDFA5"
     "FFDB9CFFDB9CFFD794FFD794FFD38CFFD38CFFCF84FFCB84FFCB84FFC77BFFC37BFFC37BFFBE73FFBA73FFBA73FFB66BFFB26BFFB26BFFAE6BFFAE6B"
     "FFAE73FFAA73FFAA73FFA673FFA273FFA67BFFA27BFFA27BFF9E7BFF9A7BF79E84F79E8CEF9A8CE7968CE79A94DE9694D69294D6969CCE929CC68E9C"
     "C692A5BD8EA5B58AA5AD8AA5A58AA59C86A59482A58C82A5847DA57B79A57379A56B79A56375A55A71A5526DA54A699C42619C425D8C39598431517B"
     "29497321416B"),
    ("18305221345A21345A29385A293C6331416331416331416339456339496B424D6B424D734A51734A51734A557B52597B52597B5A5D7B5A6184636584"
     "63658C6B698C736D8C7B719484759C8475948C7994947D949C829CA5869CAD8A9CAD8A9CB58E9CBD929CC6929CC6969CCE9A9CCE9E9CD6A29CD6A69C"
     "D6AA9CDEB2A5DEB6A5E7BAA5E7BEA5EFC3A5EFC7A5F7CBA5F7CFA5F7CFA5F7D3ADF7D3ADF7D7B5F7D7B5F7DBBDF7DFBDF7E3C6EFDFC6EFDFC6EFE3CE"
     "EFE3CEEFE7D6EFEBDEEFEBDEEFEFE7EFEBDEF7EFDEF7EBD6F7E7CEF7E7C6F7E3BDF7E3BDF7DFB5F7DFB5F7DBADF7DBADF7D7A5F7D7A5F7D39CF7D39C"
     "F7CF94F7CF94F7CB8CF7CB8CF7C784EFBE7BE7B67BDEAE7BDEAA7BDEA67BDEA27BDE9E7BD69673D69273D68E73CE8A73CE8673C68273C67D73BD7973"
     "BD7D7BBD797BBD7D84B57984B57584B5798CB5758CAD758CAD718CA56D8CA571949C7194946D948C6D948469947B69947369946B65946365945A6194"
     "5A619C5A619C525D94525D94525D944A59944A599442558C42558C42558C39518C395184395184314D84314D8431497B294573294173213C6B213863"
     "21386321345A"),
    ("081431081431101831081431101839101839181C39181C39181C39181C39181C39181C39181C39181C39212442212042212042212042212042212042"
     "29244A29244A29284A31305239385A393C6342416B4A497352517B5A59845A5D8463618C6B659473699C736D9C7B719C7B759C84799C8C7D9C947D9C"
     "94829C9C869CA58A9CA58E9CAD929CAD8E94B59294BD9694C69A94C69E9CC6A29CC6A29CC6A69CCEAEA5D6B6ADD6BAADDEC3B5D6BEADD6C3B5CEBEAD"
     "D6C7B5DECBB5DECFB5DED3BDDED7C6E7DBC6E7D7BDE7D3B5E7CFADE7CBA5E7C79CE7C394DEBE94DEBA8CDEB68CDEB284DEB284DEAE7BDEAE7BDEAA7B"
     "D6A273D69E6BD69E6BD69A63CE9663CE9263CE926BC69273C68E73C68A73BD8673BD8273B57D73B57973AD7573AD7173A56D73A5717B9C6D7B94697B"
     "8C657B84617B845D7B7B5D7B73597B6B557B63517B5A4D7B5249734A45734A4173424173424173393C73393C73393C7331387329346B29346B21306B"
     "21306B21306B213063213063212C63212C63212C6318285A18285A18285A18285A18285210245210245210245210204A10204A101C42101C42081839"
     "081839081431"),
)
STEPS = [(begins, ["#" + colors[6 * index:6 * index + 6] for colors in AIR]) for index, (begins, _) in enumerate(steps(PARTS))]

# A shade ramp has eight colours, and an engine's ramp reaches one halfway between two of its seven levels: for eight hours to be
# met, every second stretch between them must add up to what the others do. What the camera sees for some hours only
# spends its colours there; the day begins at 4:30, when nothing moves.
COURSES = {
    "day": (4.5, 5.4, 6.5, 10.95, 17.2, 18.6, 19.7, 21.4),
    "south": (10.8, 12, 15.5, 17.2, 18.1, 18.9, 19.8, 21.4),
    "roof": (8.6, 11.1, 15.5, 17.2, 18.3, 19.2, 20.1, 21.4),
    "gable": (5, 8.2, 15.2, 16.45, 17.05, 18.8, 19.65, 21.9),      # the east wall, then the west one
    "wing": (4.8, 5.5, 6.2, 7, 9.25, 11.5, 14.4, 16.5),
    "north": (4.4, 5, 5.6, 6.2, 6.9, 8.2, 11.05, 12.7),
}


def levels(hours):
    """The seven levels, in hours, that meet eight of them."""
    found = [hours[0]]
    for hour in hours[1:7]:
        found.append(2 * hour - found[-1])
    assert abs(found[-1] - hours[7]) < 1e-6, (hours, found)
    return found


COLORS = {
    "ws": "#FFF0DF #FFF5DC #F4C8A0 #CDAC9D #876C8D #6C5A80 #445183 #23375B",
    "wg": "#574478 #F8D6C1 #A98E9D #A29499 #F6DBA9 #CE848C #4B5288 #2F436B",
    "wn": "#334667 #59638F #968AAC #9999AA #9F8B8E #996B84 #474F82 #334667",
    "ls": "#DA8B53 #DE8A50 #CE7942 #A45D31 #67392D #502D2A #402B2C #402F2C",
    "le": "#402F2C #483028 #9C5A3D #DE773E #C67647 #916440 #86583A #815033",
    "ln": "#402F2C #462F29 #784830 #7F5639 #804E2E #7C392B #402A2A #402F2C",
    "rs": "#787080 #787B8B #7C7080 #635774 #35294C #272B4F #192444 #0F2041",
    "rn": "#121F40 #17284B #303C5C #3F4365 #4E526D #4C5470 #515971 #585C72",
    "top": "#1A2E50 #414672 #7C6894 #AD999D #997175 #5C4568 #2F3E69 #1A2E50",
    "living": "#FFCB6B #EAA272 #C66676 #9667A6 #516CA7 #294590 #192C5B #091B4C",
    "kitchen": "#FFCB6B #EAA272 #C66676 #9667A6 #516CA8 #2F4487 #182C5D #091B4B",
    "upper": "#FFCB6B #F1A168 #C6656E #95679F #516CA0 #314986 #0A2A5C #142151",
    "skylight": "#FFCB6B #F69968 #BF616D #976595 #596898 #364B86 #1E3061 #132250",
    "hall": "#FFCB6B #EAA372 #B56975 #A261AE #5171BB #25458A #172A63 #0F214B",
    "inside": "#B87146 #B4613F #C66676 #9667A6 #516CA7 #294590 #192C5B #091B4C",
    "dark": "#0B1930 #161F40 #3C324D #3B3B48 #3D3A49 #342840 #051840 #0B1930",
    "idle": "#373850 #343B51 #383C54 #2A2E46 #171B40 #040B2F #0C0F29 #0A1328",
    "pays": "#FFCF48 #FFD04A #FFCA40 #FFC238 #FFB244 #FFA848 #E89A44 #C88A3A",
    "paysb": "#FFD76F #FFD871 #FFD36B #FFCC65 #FFBF6A #FFB76C #EDAB67 #D29D5E",
    "poola": "#E09E72 #D99B7D #C18779 #B9827F #B7897A #B28068 #AE7C60 #AA7B5A",
    "poolb": "#D69D78 #CE9179 #A8767C #936C7E #846C78 #806366 #825850 #7B544B",
    "poolc": "#D0946C #C48974 #976776 #6E577E #584C79 #474468 #443850 #443748",
}
ROOF_SLOPE, PITCH, PHI = math.radians(35), 22, 20      # the roof; the camera over the ground; how far the sun stands before the picture
INCLINED = math.cos(ROOF_SLOPE)
COLORS |= {"glass": COLORS["living"],
           "cs": "#7FB69C #7AC6A6 #6FA26E #598B75 #275E76 #273A6C #1E3863 #0A1640",       # the car, sea-green
           "cn": "#102B50 #223878 #3F6381 #496185 #37587C #3D4871 #1D3469 #0F2B58",
           "ce": "#033071 #52AC77 #45856A #366B63 #71A875 #42806C #10546E #062662",
           "ct": "#02165A #2C6E76 #64A478 #78BD9E #8AA770 #53766F #1F5B6E #0E195D"}
RAMPS = {      # a surface: its colours, its course, how far it looks up
    "ws": ("ws", "south", 0), "wg": ("wg", "gable", 0), "wn": ("wn", "day", 0), "ls": ("ls", "south", 0), "le": ("le", "wing", 0),
    "ln": ("ln", "day", 0), "rs": ("rs", "roof", INCLINED), "rn": ("rn", "north", INCLINED), "top": ("top", "day", 1), 
    "living": ("living", "living", 0), "kitchen": ("kitchen", "kitchen", 0), "upper": ("upper", "upper", 0), "skylight": ("skylight", "upper", INCLINED),
    "hall": ("hall", "hall", 0), "inside": ("inside", "living", 0),
    "cs": ("cs", "south", 0), "cn": ("cn", "day", 0), "ce": ("ce", "gable", 0), "ct": ("ct", "day", 1), "glass": ("glass", "pane", 0),
    "dark": ("dark", "day", 0), "idle": ("idle", "roof", INCLINED), "pays": ("pays", "roof", INCLINED), "paysb": ("paysb", "roof", INCLINED),
    "poola": ("poola", "dusk", 1), "poolb": ("poolb", "dusk", 1), "poolc": ("poolc", "dusk", 1),
}
LEAF_PARTS = (9, 17, 7, 6, 8, 22, 9)      # steps of the tree from each hour of the day's course to the next
# One colour a step of the day, six digits each: the tree's shade, its lit side, its brightest leaves; the shadow on the ground.
TREE_COLORS = {
    "t": ("102831182831182831182831213039213039293842213442213442293C4A293C4A293842313C4231414A31414A29414A31454A394D52314D52395152"
        "394D4A42555242514A42514A4A59524A59524A554A4A594A4A5D4A4A614A52654A4A654A4A694A4A69424A6942526942526942526942526942526539"
        "526542526142526142525D42525D424A59424A55424A51424A51424A51424A554A424D42424D42424D42424D4242514A394942394942394D4A314542"
        "31454231454229414229414229414229414229414229454A21414A213C42213C42183439183439103039183039182C31102831102831102831"),
    "u": ("183439213C42213C42293C4229414A29414A314952314952394D5239515A31515A39555A42595A4A5D5A52615A52615A52655A5A695A5A6D5A63715A"
        "6B755A6B755A73795A73795A7B7D5A7B825A84865A848A5A848E5A84925A7B925A7B965A7B9A5A7B9E5A849E5A849A528496528C96528C9652949652"
        "8C924A8C8E4A8C8A4A84864A84824A84824A847D4A847D4A7B794A7B794A73754A73754A6B714A6B714A636D4A6371525A6D4A5A6D525A6952526552"
        "5265525265524A61524A6152425D52425D52395D52395952315952315552294D4A294D4A21494A29494A21454A18414A183C42213C42183439"),
    "v": ("29454A31494A29494A31515239555239595A425D5A4A615A4A655A4A6963526D635A71635A75636379636B7D6373826B7B866B7B8663848A638C8E6B"
        "94926B9C966B9C966BA59A6BADA273B5A673BDAA73BDAE73B5AE73B5B273B5B673B5BA73B5BE73B5C37BB5C373BDC373C6C373C6BE6BCEBE63D6BE63"
        "D6BA63D6B663D6B263D6AE63D6AA63D6A663D6A263D69E63CE9A63C69A63C69A63BD9663B5966BAD9263A58E63A5926B9C8E6B948A6B8C866B8C8A6B"
        "84866B848A6B7B866B73826B6B7D636379635A75635271634A6D63426D6342696339656339615A395D5A39595A31515229494A31494A29454A"),
}
SHADOWS = (
    "081431101C3918204218244A212C52212C5229345A313C6339416B3945734249734A517B5255845A5D8C63618C63658C6B6994736D947B719C8475A5"
    "8479A58C7DA58C82AD8C86AD948AB5948EB5948EB59492B59496B5949AB59CA2BD9CA6BD9CA2B59CA2B5A5AABDA5A6B5A5A6B5A5A6B5A5A2ADA5A2AD"
    "A59EAD9C96A5948E9C948A9C94869C94829C8C7D948C79948C759484718C846D8C84698C84658C7B61847B5D847B59847355846B517B6B5184634D7B"
    "5A497B52497B4A457B4A457B42417B39417B313C7B29387321346B213063212C5A18285218244A102042101C39081839")
INK, BLACK, WHITE, CREAM, TONES = "#2B2A44", "#000004", "#FFFFFF", "#F6EAD2", 10
FIGURE_TONES = [mix(INK, BLACK, min(1, i / 7)) for i in range(TONES)] + [mix(WHITE, CREAM, max(0, i - 2) / 7) for i in range(TONES)]


def six(text, index):
    return "#" + text[6 * index:6 * index + 6]


def classes():
    """Every class. The engine finds a picked one by walking this list, so what a turn picks at each step stands first."""
    made = {}
    for step, color in enumerate(FIGURE_TONES):
        made[f"ink{step}"] = {"fill-color": color, "background-color": color, "border-radius": 100}
        made[f"smoke{step}"] = {"fill-color": mix("#FFFFFF", "#B9C6E6", step / 19), "background-color": mix("#FFFFFF", "#B9C6E6", step / 19), "border-radius": 100, "opacity": round(46 - 16 * step / 19)}
    made.update({f"{name}{step}": {"fill-color": six(colors, step)} for name, colors in TREE_COLORS.items() for step in range(sum(LEAF_PARTS) + 1)})
    for index, (_, colors) in enumerate(steps(SHADE_PARTS)):
        far, near = colors[3:5]
        dark = oklab(far)[0] < .55
        # numbered from 100: in a scene a class `shadow1` beside `shadow10` would be a shade ramp
        made[f"z{100 + index}"] = {"fill-color": six(SHADOWS, index)}
        made[f"r{index}"] = {"stroke-width": 1, "stroke-color": mix(mix(far, near, .5), "#FFFFFF" if dark else "#4A3A50", .24 if dark else .3)}
    for name, (colors, _, _) in RAMPS.items():
        made.update({f"{name}{index}": {"fill-color": color} for index, color in enumerate(COLORS[colors].split())})
    made["sun_was"] = {"background-color": "#FFC238", "border-radius": 100}
    made["sun_comes"] = {"background-color": "#FFE7A8", "border-radius": 100, "opacity": 80}
    made["charging"] = {"fill-color": "#FFDC84"}
    # what is dark at every hour, or shines by itself, has one colour
    made |= {name: {"fill-color": color} for name, color in (("frame", "#171D30"), ("cell", "#232A48"), ("full", "#FFC93F"), ("hub", "#6F7288"), ("lid", "#4A4C68"), ("rear", "#8E3B3C"))}
    made["beam"] = {"fill-color": "#FFF6D8"}
    made["hall_open"] = {"fill-color": "#FFCB6B"}
    made["drop"] = {"stroke-color": "#DCE6F6", "stroke-width": 1, "opacity": 60}
    made["stroke"] = {"background-color": "#FFC238", "border-radius": 100}
    made["spot"] = {"border-radius": "9mm", "while": [{"state": "pressed", "background-color": "#FFFFFF", "background-opacity": 26, "duration": [0, 260]}]}
    made["flue"] = {"fill-color": "#0A1122"}
    made["star"] = {"background-color": "#C9D6F2", "opacity": 70}
    return made


# ---- expressions -------------------------------------------------------------------------------------------------------
def number(value):
    text = f"{round(float(value), 4):.4f}".rstrip("0").rstrip(".")
    return "0" if text in ("", "-0") else text


def percent(value):
    return f"{round(float(value), 2):g}%"


def bindings(prefix, terms):
    """A long sum as as few names as a value's 255 bytes allow."""
    parts = [""]
    for term in terms:
        if len(parts[-1]) + len(term) > 250:
            parts.append("")
        parts[-1] += ("+" if parts[-1] else "") + term
    return {f"{prefix}{index}": "{" + part + "}" for index, part in enumerate(parts)}


def along(hours, knots):
    """A line through `knots` at `hours`, flat before the first and after the last."""
    return [f"{number(knots[i + 1] - knots[i])}*clamp(({HOUR}-{number(hours[i])})/{number(hours[i + 1] - hours[i])},0,1)" for i in range(len(hours) - 1)]


SHADE_BINDING = bindings("shade", along([row[0] for row in SKY], [sum(SHADE_PARTS[:index]) for index in range(len(SKY))]))
SHADE_STEP = f"floor({'+'.join(SHADE_BINDING)})%{sum(SHADE_PARTS)}"         # the last hour's step is the first's: night
LEAF_BINDING = bindings("leaf", along(COURSES["day"], [sum(LEAF_PARTS[:index]) for index in range(8)]))
LEAF = f"round({'+'.join(LEAF_BINDING)})"
CLOCK = {"hour": f"{{4.5+wrap({HOUR}-4.5,24)}}", "north": f"{{wrap({HOUR}+8,24)-8}}"}       # each begins where its surfaces are out of sight, or dark
DUSK = f"{{6*clamp(max(({HOUR}-17.9)/3.6,(6.6-{HOUR})/2),0,1)}}"


def turns(evening, morning, sooner=""):
    """Which of its tones a figure takes: ink by day, cream by night, darkest and whitest where the air passes the middle."""
    return f"{{floor(clamp({HOUR}<12?{TONES}-5*({HOUR}-{morning}):{TONES}+5*({HOUR}-{evening}){sooner},0,{2 * TONES - .1}))}}"


FIGURE, SMOKE = "{'ink{tone}'}", "{'smoke{tone}'}"
TURN = f"15*{HOUR}-{270 - PHI}"
FACING = {"c": f"{{cos({TURN})}}", "s": f"{{sin({TURN})}}"}

ROOMS = {"living": (16.5, 23.9), "kitchen": (16.2, 22.6), "upper": (17.3, 23.95), "hall": (16.8, 31.4)}        # when a lamp comes on and goes, past 24 the next day
COMES, GOES = 2, 2.6        # hours a lamp takes to come up, and to go: at half a degree a frame no pane changes by a step the eye sees


def lamps(rooms):
    """Each room's lamp, 0 dark to 1 lit: its switch now, and a quarter of an hour away what the day's course says of the hour."""
    made = {}
    for room in rooms:
        since = f"wrap(now+{AHEAD}-{room}_c,24)"
        course = f"clamp(min({since}/{COMES},({room}_d-{room}_c-{since})/{GOES}),0,1)"
        made[room] = f"{{linked*({room}_on+clamp(abs({AHEAD})*5,0,1)*({course}-{room}_on))}}"
    return made


# Where a room's panes stand on their ramp: 0 lit, 3.5 the sky of the day, 6 night.
DARK = f"{{3.5+2.5*clamp(max(({HOUR}-17)/3.4,(7.6-{HOUR})/3),0,1)}}"


def curve(prefix, hours, reach):
    return [f"{prefix}{hour}*max(0,1-abs({HOUR}-{hour})/{reach})" for hour in hours]


AWAY = f"clamp(abs({AHEAD})*4,0,1)"


def day_and_now(prefix, terms, key, each, day=""):
    """A course of the day in as many names as the limits ask (255 bytes, eight keys each), added up: an hour away what it says, now what the server reports."""
    parts = [f"{{({'+'.join(terms[at:at + each])})*{AWAY}{day}}}" for at in range(0, len(terms), each)] + [f"{{{key}*(1-{AWAY})}}"]
    return {f"{prefix}{index}": part for index, part in enumerate(parts)}


SUNNY = day_and_now("m", curve("s", (8, 10, 12, 14, 16, 18), 2), "sun", 3, f"*(now+{AHEAD}<24?1:sun_next)")
USED = day_and_now("n", [f"u0*max(0,1-abs(wrap({HOUR}+12,24)-12)/3)"] + curve("u", (3, 6, 9, 12, 15, 18, 21), 3), "use", 4)
ENERGY = {**SUNNY, **USED}
SUN, USE = f"({'+'.join(SUNNY)})", f"({'+'.join(USED)})"

# ---- the house, in metres ----------------------------------------------------------------------------------------------
X0, X1, DEPTH, EAVE = -6.6, 4.2, 2.95, 2.95
RISE = math.tan(ROOF_SLOPE)
RIDGE = EAVE + DEPTH * RISE
WING = (X1, 7.9, -2.35, 1.35, 2.5)
OVER_EAVE, OVER_GABLE, THICK, FLUE = .62, .42, .16, 7.7
ON_SOUTH, ON_NORTH, ON_WEST, ON_EAST = 1, 4, 5, 6      # the faces of the main house's extrusion
TREE_AT, TREE_HEIGHT = (-5.5, -5.5), 5.4               # due north-west: before the house only in the small hours
RING = 9.7


def roof_height(across):
    return RIDGE - RISE * abs(across)


def face(name, points, on=None, **more):
    node = {"type": "face", "class": name, "points": [[round(value, 3) for value in point] for point in points], **more}
    return node if on is None else {**node, "on-face": on}


def upright(axis, plane, start, end, low, high):
    """A rectangle on a wall that runs along `axis`."""
    return [((along_wall, plane, z) if axis == "x" else (plane, along_wall, z)) for along_wall, z in ((start, low), (end, low), (end, high), (start, high))]


BAR = .075


def window(on, axis, plane, start, end, low, high, room, panes=1):
    width = (end - start - (panes - 1) * BAR) / panes
    lights = [start + index * (width + BAR) for index in range(panes)]
    return [face("frame", upright(axis, plane, start - BAR, end + BAR, low - BAR, high + BAR), on)] + \
           [face(room, upright(axis, plane, left, left + width, low, high), on) for left in lights]


def living_room(on, axis, plane, start, end, low, high):
    """What shows behind the living room's glass once its lamp is on, and the bars again over it."""
    def inside(left, right, bottom, top):       # its darker colours are the pane's own: it comes up with the lamp
        return face("inside", upright(axis, plane, left, right, bottom, top), on, hidden="{living<0.6}")
    middle = (start + end) / 2
    seen = [inside(start, end, low, low + .3)]
    if axis == "x":         # an armchair
        seen += [inside(end - 1.8, end - .55, low + .3, low + .78), inside(end - .8, end - .55, low + .78, low + 1.25)]
    else:                   # a table, the lamp over it
        seen += [inside(middle - .95, middle + .95, .95, 1.05), inside(middle - .8, middle - .7, .3, .95),
                 inside(middle + .7, middle + .8, .3, .95), inside(middle + .23, middle + .27, 1.95, high), inside(middle, middle + .5, 1.65, 1.95)]
    width = (end - start - 3 * BAR) / 4
    return seen + [face("frame", upright(axis, plane, start + i * (width + BAR) - BAR, start + i * (width + BAR), low, high), on) for i in (1, 2, 3)]


def cuboid(x0, x1, y0, y1, z0, z1, sides, top, more=()):
    north, south, west, east = sides
    return {"type": "cuboid", "class": top, "position": [round((x0 + x1) / 2, 3), round((y0 + y1) / 2, 3), round(z0, 3)],
            "size": [round(x1 - x0, 3), round(y1 - y0, 3), round(z1 - z0, 3)], "children": [
                face(north, upright("x", y0, x0, x1, z0, z1), 0), face(south, upright("x", y1, x0, x1, z0, z1), 1),
                face(west, upright("y", x0, y0, y1, z0, z1), 2), face(east, upright("y", x1, y0, y1, z0, z1), 3), *more]}


def extrusion(x0, x1, outline, **more):
    return {"type": "extrusion", "position": [round((x0 + x1) / 2, 3), 0, 0], "size": [round(x1 - x0, 3)],
            "points": [[round(y, 3), round(z, 3)] for y, z in outline], **more}


BODY = [(-DEPTH, 0), (DEPTH, 0), (DEPTH, EAVE), (0, RIDGE), (-DEPTH, EAVE)]


def main_house():
    walls = [face("ws", upright("x", DEPTH, X0, X1, 0, EAVE), ON_SOUTH), face("wn", upright("x", -DEPTH, X0, X1, 0, EAVE), ON_NORTH)]
    for plane, on, name in ((X0, ON_WEST, "wg"), (X1, ON_EAST, "wg")):
        walls.append(face(name, [(plane, y, z) for y, z in BODY], on))
        for side in (1, -1):        # the verge's shadow, in the colour of a wall the sun never reaches
            walls.append(face("wn", [(plane, 0, RIDGE + .1), (plane, side * DEPTH, EAVE + .1), (plane, side * DEPTH, EAVE - .34), (plane, 0, RIDGE - .34)], on))
        walls.append(face("wn", upright("y", plane, -DEPTH, DEPTH, 0, .14), on))
    walls += [face("wn", upright("x", DEPTH, X0, X1, EAVE - .42, EAVE), ON_SOUTH), face("wn", upright("x", DEPTH, X0, X1, 0, .14), ON_SOUTH)]
    south = window(ON_SOUTH, "x", DEPTH, -6.0, -1.7, .1, 2.32, "living", 4) + living_room(ON_SOUTH, "x", DEPTH, -6.0, -1.7, .1, 2.32)
    south += [face("frame", upright("x", DEPTH, -1.12, -.02, 0, 2.4), ON_SOUTH), face("ls", upright("x", DEPTH, -1.05, -.09, 0, 2.33), ON_SOUTH),
              face("hall_open", upright("x", DEPTH, -1.05, -.62, 0, 2.33), ON_SOUTH, hidden="{locked}"), face("frame", upright("x", DEPTH, -.66, -.62, 0, 2.33), ON_SOUTH, hidden="{locked}")]
    south += window(ON_SOUTH, "x", DEPTH, .75, 3.45, 1.0, 2.32, "kitchen", 3)
    west = window(ON_WEST, "y", X0, -2.3, 2.3, .1, 2.45, "living", 4) + living_room(ON_WEST, "y", X0, -2.3, 2.3, .1, 2.45)
    sill, peak = 3.02, RIDGE - .62          # the bedroom's window follows the roof
    half = (peak - sill) / RISE
    west.append(face("frame", [(X0, -half - 2.2 * BAR, sill - BAR), (X0, half + 2.2 * BAR, sill - BAR), (X0, 0, peak + 1.2 * BAR)], ON_WEST))
    west += [face("upper", [(X0, side * half, sill), (X0, side * .04, sill), (X0, side * .04, peak - .04 * RISE)], ON_WEST) for side in (-1, 1)]
    east = window(ON_EAST, "y", X1, -.75, .75, 3.0, 4.15, "upper", 2)
    north = window(ON_NORTH, "x", -DEPTH, -5.3, -4.3, 1.15, 2.25, "upper")
    north += [face("frame", upright("x", -DEPTH, 1.0, 2.1, 0, 2.4), ON_NORTH), face("ln", upright("x", -DEPTH, 1.4, 2.03, 0, 2.33), ON_NORTH),
              face("hall", upright("x", -DEPTH, 1.07, 1.33, 0, 2.33), ON_NORTH)]
    north += window(ON_NORTH, "x", -DEPTH, -2.9, .1, 1.45, 2.25, "kitchen", 4)
    return extrusion(X0, X1, BODY, **{"class": "wn"}, open=[2, 3], children=walls + south + west + east + north)


def on_roof(side, start, end, from_ridge, to_ridge, name):
    corners = ((start, from_ridge), (end, from_ridge), (end, to_ridge), (start, to_ridge))
    return face(name, [(x, side * y, roof_height(y) + THICK) for x, y in corners])


def roof(side):
    edge, start, end = DEPTH + OVER_EAVE, X0 - OVER_GABLE, X1 + OVER_GABLE
    decals = []
    if side < 0:
        sheet = (end - start) / 10
        decals += [on_roof(side, start + i * sheet - .03, start + i * sheet + .03, 0, edge, "top") for i in range(1, 10)]
        for index in (2, 6):
            left, right = start + index * sheet + .19, start + (index + 1) * sheet - .19
            decals += [on_roof(side, left - .07, right + .07, 1.1, 2.3, "frame"), on_roof(side, left, right, 1.18, 2.22, "skylight")]
    outline = [(0, RIDGE + THICK), (side * edge, roof_height(edge) + THICK), (side * edge, roof_height(edge)), (0, RIDGE)]
    # The slab itself has the slope's shade and its thin edges are decals: seen almost along the slope, a decal that covered it went first.
    rims = [face("frame", upright("x", side * edge, start, end, roof_height(edge), roof_height(edge) + THICK), 1)]
    rims.append(face("rn", [(x, side * y, roof_height(y)) for x, y in ((start, 0), (end, 0), (end, edge), (start, edge))], 2))
    rims += [face("frame", [(plane, y, z) for y, z in outline], on) for plane, on in ((start, 4), (end, 5))]
    return extrusion(start, end, outline, **{"class": "rs" if side > 0 else "rn"}, children=[{**decal, "on-face": 0} for decal in decals] + rims)


def wing():
    x0, x1, y0, y1, top = WING

    def boards(on, axis, plane, start, end):
        count = round((end - start) / .72)
        width = (end - start) / count
        return [face("frame", upright(axis, plane, start + i * width - .022, start + i * width + .022, 0, top), on) for i in range(1, count)]
    more = [face("ln", upright("x", y1, x0, x1, top - .34, top), 1), *boards(1, "x", y1, x0, x1), *window(1, "x", y1, 4.75, 7.15, .1, 2.0, "kitchen", 2),
            *boards(3, "y", x1, y0, y1), *window(3, "y", x1, -1.75, .55, 1.0, 2.0, "kitchen", 2), *boards(0, "x", y0, x0, x1)]
    return [cuboid(x0, x1, y0, y1, 0, top, ("ln", "ls", "ln", "le"), "top", more),
            cuboid(x0 + .02, x1 + .35, y0 - .3, y1 + .5, top, top + .19, ("frame",) * 4, "top")]


HOPE = f"{{clamp(({AHEAD})/1.5,0,1)}}"        # how much of the picture is only expected: nothing now, all of it an hour and a half ahead


def panels():
    """Twelve panels of gold, one after another as the sun covers more of the house's use: the dark that covers the rest is what moves.
    Of an hour still to come they are only edges."""
    width, gap, (high, middle, low) = 1.44, .1, (.40, 1.79, 3.18)
    left = X0 + (X1 - X0 - (6 * width + 5 * gap)) / 2
    right, on = left + 6 * width + 5 * gap, {"on-face": 0}
    shown = []
    for index in range(12):
        start, (top, foot) = left + index % 6 * (width + gap), ((high, middle), (middle, low))[index // 6]
        shown.append({**on_roof(1, start, start + width, top, foot, "pays" if (index + index // 6) % 2 else "paysb"), **on})
    for index in range(12):
        start, (top, foot) = left + index % 6 * (width + gap), ((high, middle), (middle, low))[index // 6]
        across, down = start + width / 2, (top + foot) / 2

        def edge(centre, half):
            return f"{number(centre)}{'+' if half > 0 else '-'}{number(abs(half))}*hope"
        points = [[f"{{{edge(across, sx * width * .36)}}}", f"{{{edge(down, sy * (foot - top) * .36)}}}", f"{{{number(RIDGE + THICK)}-{number(RISE)}*({edge(down, sy * (foot - top) * .36)})}}"]
                  for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        shown.append({"type": "face", "class": "rs", **on, "points": points, "hidden": "{hope<=0}"})
    for row, (top, foot) in enumerate(((high, middle), (middle, low))):
        dark = on_roof(1, left, right + .04, top - .04 * (row == 0), foot + .04 * row, "idle")        # a little past the gold, whose edge would shine through
        dark["points"][0][0] = dark["points"][3][0] = f"{{{number(left - .04)}+{number((right - left + .08) / 6)}*clamp(linked*12*{SUN}/max({USE},0.1)-{6 * row},0,6)}}"
        shown.append({**dark, **on})
    shown += [{**on_roof(1, left + i * (width + gap) - gap, left + i * (width + gap), high, low, "rs"), **on} for i in range(1, 6)]
    shown.append({**on_roof(1, left, right, middle - .05, middle + .05, "rs"), **on})
    field = [(high, roof_height(high) + THICK + .01), (low, roof_height(low) + THICK + .01), (low, roof_height(low) + THICK), (high, roof_height(high) + THICK)]
    return extrusion(left, right, field, **{"class": "idle"}, open=[1, 2, 3, 4, 5], children=shown)


BANK = (.75, 3.45, DEPTH, 3.32, .02, .86)        # the battery, under the kitchen's window
CAR = (4.5, 8.3, 3.55, 5.15)


def battery():
    """Five cells behind one glass, as many of them gold as the battery is full."""
    x0, x1, y0, y1, z0, z1 = BANK
    width, low, high = (x1 - x0 - .12) / 5, z0 + .14, z1 - .14
    cells = []
    for index in range(5):
        left = x0 + .1 + index * width
        cells += [face("cell", upright("x", y1, left, left + width - .08, low, high), 1)]
        gold = face("full", upright("x", y1, left, left + width - .08, low, high), 1)
        gold["points"][1][0] = gold["points"][2][0] = f"{{{number(left)}+{number(width - .08)}*clamp(linked*level/20-{index},0,1)}}"
        cells.append(gold)
    return cuboid(x0, x1, y0, y1, z0, z1, ("frame",) * 4, "lid", cells)


def car():
    """It stands beside the wing, its charge a band of light along its side."""
    x0, x1, y0, y1 = CAR
    body, waist = (.26, .86), 1.42
    wheels = []
    for on, plane in ((1, y1), (0, y0)):
        for middle in (x0 + .78, x1 - .78):
            wheels += [face(name, [(middle + radius * math.cos(math.radians(at)), plane, .36 + radius * math.sin(math.radians(at))) for at in range(0, 360, 36)], on)
                       for name, radius in (("frame", .37), ("hub", .17))]
        track = upright("x", plane, x0 + 1.3, x1 - 1.3, .52, .68)
        gold = upright("x", plane, x0 + 1.3, x1 - 1.3, .52, .68)
        gold[1] = (f"{{{number(x0 + 1.3)}+{number(x1 - x0 - 2.6)}*linked*load/100}}",) + gold[1][1:]
        gold[2] = (gold[1][0],) + gold[2][1:]
        wheels += [face("cell", track, on), {"type": "face", "class": "full", "points": [[*map(lambda v: v if isinstance(v, str) else round(v, 3), point)] for point in gold], "on-face": on}]
    lamps_ = [face("full", upright("y", x1, y, y + .34, .55, .72), 3) for y in (y0 + .14, y1 - .48)] + [face("rear", upright("y", x0, y, y + .3, .55, .72), 2) for y in (y0 + .12, y1 - .42)]
    wink = "abs(wrap(g.uptime/6000,1)-0.36)>0.05||abs(wrap(g.uptime/6000,1)-0.36)<0.018"        # twice, every six seconds: it can be touched
    lamps_ += [face("beam", upright("y", x1, y, y + .34, .55, .72), 3, hidden=f"{{{wink}}}") for y in (y0 + .14, y1 - .48)]
    lamps_ += [face("beam", upright("y", x0, y, y + .3, .55, .72), 2, hidden=f"{{{wink}}}") for y in (y0 + .12, y1 - .42)]
    shell = cuboid(x0, x1, y0, y1, *body, ("cn", "cs", "ce", "ce"), "ct", wheels + lamps_)
    middle, half, top, slope = (x0 + x1) / 2 - .2, 1.3, .8, .12
    inset = lambda share: half - (half - top) * share        # noqa: E731
    glass = []
    for on, plane, in ((1, y1 - .1), (0, y0 + .1)):
        side = -1 if on == 1 else 1
        for left, right in ((-1, -.04), (.04, 1)):
            glass.append(face("glass", [(middle + (left * inset(.12) + (.1 if left == -1 else 0)), plane + side * slope * .12, body[1] + .07), (middle + (right * inset(.12) - (.1 if right == 1 else 0)), plane + side * slope * .12, body[1] + .07),
                                        (middle + (right * inset(.85) - (.1 if right == 1 else 0)), plane + side * slope * .85, waist - .08), (middle + (left * inset(.85) + (.1 if left == -1 else 0)), plane + side * slope * .85, waist - .08)], on))
    for on, sign in ((2, -1), (3, 1)):
        glass.append(face("glass", [(middle + sign * inset(share), y, z) for share, y, z in ((.1, y0 + .2, body[1] + .06), (.1, y1 - .2, body[1] + .06), (.88, y1 - .3, waist - .07), (.88, y0 + .3, waist - .07))], on))
    cabin = {"type": "cuboid", "class": "ct", "position": [round(middle, 3), round((y0 + y1) / 2, 3), body[1]], "size": [2 * half, round(y1 - y0 - .2, 3), round(waist - body[1], 3), 2 * top, round(y1 - y0 - .2 - 2 * slope, 3)],
             "children": [face(name, points, on) for name, on, points in (
                 ("cs", 1, [(middle - half, y1 - .1, body[1]), (middle + half, y1 - .1, body[1]), (middle + top, y1 - .1 - slope, waist), (middle - top, y1 - .1 - slope, waist)]),
                 ("cn", 0, [(middle - half, y0 + .1, body[1]), (middle + half, y0 + .1, body[1]), (middle + top, y0 + .1 + slope, waist), (middle - top, y0 + .1 + slope, waist)]),
                 ("ce", 2, [(middle - half, y0 + .1, body[1]), (middle - half, y1 - .1, body[1]), (middle - top, y1 - .1 - slope, waist), (middle - top, y0 + .1 + slope, waist)]),
                 ("ce", 3, [(middle + half, y0 + .1, body[1]), (middle + half, y1 - .1, body[1]), (middle + top, y1 - .1 - slope, waist), (middle + top, y0 + .1 + slope, waist)]))] + glass}
    return [shell, cabin]


def leaf():
    """The kitchen's window stands open, and every six seconds the glass catches the light: somebody should look."""
    hinge, wide, low, high, swing = 3.45, .86, 1.0, 2.32, math.radians(62)
    along_leaf, out = (-math.cos(swing), math.sin(swing)), (math.sin(swing), math.cos(swing))
    made = []
    for name, near, far, inset, lift in (("frame", 0, wide, 0, 0), ("glass", .07, wide - .08, .08, .03), ("beam", .07, wide - .08, .08, .05)):
        for side in (1, -1):
            (x0, y0), (x1, y1) = ((hinge + along_leaf[0] * at + side * lift * out[0], DEPTH + .02 + along_leaf[1] * at + side * lift * out[1]) for at in (near, far))
            points = [(x0, y0, low + inset), (x1, y1, low + inset), (x1, y1, high - inset), (x0, y0, high - inset)]
            made.append(face(name, points[::side], hidden="{!kitchen_w||abs(wrap(g.uptime/6000,1)-0.6)>0.022}" if name == "beam" else "{!kitchen_w}"))
    return made


LEVEL = "{" + "+".join(f"b{hour}*max(0,1-abs(wrap(now+{AHEAD}{12 - hour:+d},24)-12)/6)" for hour in (0, 6, 12, 18)) + "}"        # the battery's course in per cent
LOAD = f"{{min(car_goal,car+car_rate*max(0,now+{AHEAD}-car_from))}}"        # the car's: what it has, and what the plan adds
YARD = ("cs", "cn", "ce", "ct", "glass")


def chimney(low):
    return cuboid(-.2, .2, -.2, .2, low, FLUE, ("dark",) * 4, "flue")


def shadow_casters():
    x0, x1, y0, y1, top = WING
    edge = DEPTH + OVER_EAVE
    solids = [extrusion(X0, X1, BODY),
               extrusion(X0 - OVER_GABLE, X1 + OVER_GABLE, [(-edge, roof_height(edge)), (edge, roof_height(edge)), (0, RIDGE + THICK)]),
               cuboid(x0, x1 + .35, y0 - .3, y1 + .5, 0, top + .19, ("dark",) * 4, "dark"), chimney(3), cuboid(CAR[0], CAR[1], CAR[2], CAR[3], .1, .95, ("dark",) * 4, "dark")]
    kept = ("type", "position", "size", "points")
    return [{**{key: value for key, value in solid.items() if key in kept}, "class": SHADOW, "cast": True} for solid in solids]


SHADOW = f"{{'z{{100+{SHADE_STEP}}}'}}"


def window_light():
    """What a lit window lays on the ground: a patch a pane, wider and dimmer with the distance, longer as its lamp comes up."""
    patches = []

    def fan(room, axis, wall, start, end, away, seen, panes, reach=3.6):
        width, middle = (end - start - (panes - 1) * .16) / panes, (start + end) / 2
        for letter, near, far in (("a", 0, .30), ("b", .30, .56), ("c", .56, 1)) if reach > 3 else (("a", 0, .40), ("b", .40, 1)):
            for index in range(panes):
                left = start + index * (width + .16)
                corners = []
                for edge, out in ((left, near), (left + width, near), (left + width, far), (left, far)):
                    side, ahead = (f"{{{number(edge)}+{number((edge - middle) * .2 * out * reach)}*{room}*low}}", f"{{{number(wall)}+{number(away * out * reach)}*{room}*low}}") if out else (round(edge, 3), wall)
                    corners.append([side, ahead, 0] if axis == "x" else [ahead, side, 0])
                if (away > 0) != (axis == "x"):
                    corners.reverse()        # wound the other way it would face the ground
                patches.append({"type": "face", "class": "pool" + letter, "points": corners, "hidden": f"{{{room}*low<0.02||!{seen}}}"})
    fan("living", "y", X0, -2.3, 2.3, -1, "west", 4)
    fan("living", "x", DEPTH, -6.0, -1.7, 1, "south", 4)
    fan("kitchen", "x", DEPTH, .75, 3.45, 1, "south", 3, 2.6)
    fan("kitchen", "x", WING[3], 4.75, 7.15, 1, "south", 2, 2.6)
    fan("hall", "x", -DEPTH, 1.07, 1.33, -1, "north", 1, 2.4)
    return patches


LOW = f"{{clamp(max(({HOUR}-17.8)/1.2,(6-{HOUR})/1.2),0,1)}}"        # the dusk that lets a room's light be seen on the ground


# ---- drawn flat --------------------------------------------------------------------------------------------------------
# A round thing looks the same from every side, so a tree is an outline. Straight cuts: each edge is paid for on every row.
TREE = (       # its tone, its box and its outline, in hundredths of its height; the leaves are apart, a path costs its rows times its edges
    ("t", (26, 61, 22, 39), ("M33.9 100L35 62L38 62L39.3 100ZM35.6 76L26 62L28 61L36.4 71ZM37 80L46 63L47.8 64L38 85Z")),
    ("t", (4, 3, 64, 68), ("M25.4 12L26.6 9L28.6 6.4L31.2 4.5L34.3 3.3L37.5 3L40.7 3.6L43.6 5L46.1 7.2L47.9 9.9L48.8 13L52.2 13.4L55.3 "
        "14.8L57.9 16.9L59.8 19.7L60.8 22.9L60.9 26.3L60.1 29.6L63 31.4L65.3 33.9L66.8 37L67.5 40.3L67.2 43.7L66 "
        "46.9L64 49.7L64.9 52.4L64.9 55.3L64.1 58L62.6 60.5L60.5 62.4L57.9 63.6L55 64L52.2 63.6L50.4 66.2L48.1 "
        "68.3L45.3 69.7L42.3 70.4L39.1 70.4L36.1 69.5L33.4 67.9L31.2 65.7L28.1 67.3L24.7 68L21.3 67.7L18.1 66.5L15.3 "
        "64.5L13.2 61.7L11.9 58.5L11.5 55.1L12.1 51.7L9.3 50.2L7 48.1L5.3 45.5L4.3 42.6L4 39.4L4.5 36.3L5.8 33.5L7.8 "
        "31L10.3 29.2L13.2 28L12.5 24.6L12.8 21.3L14 18.1L16.1 15.4L18.8 13.4L22 12.3L25.4 12Z")),
    ("u", (7, 6, 36, 56), ("M24.7 16.2L24.6 13.3L25.4 10.6L27.1 8.3L29.5 6.8L32.3 6L35.1 6.3L37.7 7.4L39.8 9.3L41.1 11.9L41.5 14.7L41 "
        "17.5L39.6 19.9L41.4 21.8L42.6 24.2L43 26.8L42.7 29.4L41.6 31.9L39.8 33.9L37.6 35.3L35 35.9L35.9 38.4L36 "
        "40.9L35.3 43.4L34 45.6L32.1 47.4L29.8 48.5L31.3 50.8L32 53.4L31.7 56.1L30.6 58.5L28.7 60.4L26.3 61.6L23.7 "
        "62L21.1 61.4L18.8 60L17.1 58L16.1 55.4L16.1 52.8L17 50.2L18.6 48.1L15.9 48.5L13.2 48L10.8 46.7L8.9 44.7L7.8 "
        "42.3L7.5 39.5L8.1 36.9L9.5 34.5L11.6 32.8L14.1 31.7L16.8 31.5L15.1 29.3L14.1 26.5L14.1 23.7L15 20.9L16.7 "
        "18.6L19 16.9L21.8 16.1L24.7 16.2Z")),
    ("u", (44, 27, 12, 12), ("M56 33L55.5 35.3L54.2 37.2L52.3 38.5L50 39L47.7 38.5L45.8 37.2L44.5 35.3L44 33L44.5 30.7L45.8 28.8L47.7 "
        "27.5L50 27L52.3 27.5L54.2 28.8L55.5 30.7L56 33Z")),
    ("u", (39, 50, 12, 12), ("M51 56L50.5 58.3L49.2 60.2L47.3 61.5L45 62L42.7 61.5L40.8 60.2L39.5 58.3L39 56L39.5 53.7L40.8 51.8L42.7 "
        "50.5L45 50L47.3 50.5L49.2 51.8L50.5 53.7L51 56Z")),
    ("v", (7, 6, 29, 36), ("M35.6 10.8L35.1 12.8L33.9 14.4L32 15.3L30 15.3L28.1 14.4L26.9 12.8L26.4 10.8L26.9 8.8L28.1 7.2L30 6.3L32 "
        "6.3L33.9 7.2L35.1 8.8L35.6 10.8ZM23.2 22.2L22.7 24.2L21.5 25.8L19.6 26.7L17.6 26.7L15.7 25.8L14.5 24.2L14 "
        "22.2L14.5 20.2L15.7 18.6L17.6 17.7L19.6 17.7L21.5 18.6L22.7 20.2L23.2 22.2ZM16.8 37L16.3 39L15.1 40.6L13.2 "
        "41.5L11.2 41.5L9.3 40.6L8.1 39L7.6 37L8.1 35L9.3 33.4L11.2 32.5L13.2 32.5L15.1 33.4L16.3 35L16.8 37Z")),
    ("v", (16, 27, 36, 29), ("M51.8 30.6L51.4 32.1L50.3 33.2L48.8 33.6L47.3 33.2L46.2 32.1L45.8 30.6L46.2 29.1L47.3 28L48.8 27.6L50.3 "
        "28L51.4 29.1L51.8 30.6ZM24.3 51.4L23.9 53.2L22.7 54.5L21 55.2L19.2 55L17.7 53.9L16.8 52.3L16.8 50.5L17.7 "
        "48.9L19.2 47.8L21 47.6L22.7 48.3L23.9 49.6L24.3 51.4Z")),
)
TREE_SHADE = [(-.012, 0), (-.012, .32), (-.19, .31), (-.29, .40), (-.30, .52), (-.25, .62), (-.27, .74), (-.12, .90), (0, .98),
              (.13, .88), (.27, .77), (.24, .68), (.31, .59), (.29, .46), (.16, .33), (.012, .32), (.012, 0)]     # its outline: aside and up, of its height
# Hanken Grotesk Medium (SIL Open Font License 1.1), its figures each in the middle of a cell 236 wide: they stand still while they change.
FIGURE_HEIGHT, CAP, CELL = 128, 120, 101
WIDTHS = {":": 19, ".": 19, "k": 78, "W": 160}
FIGURES = {
    "0": ("M51 124L62 123L71 119L78 112L83 104L86 95L89 84L90 63L89 41L86 31L83 22L78 13L71 7L61 3L50 1L38 3L29 7L22 14L17 22L14 32L12 42L10 63L12 "
        "84L14 94L17 104L22 112L30 119L39 123ZM51 108L44 107L39 104L35 100L32 95L28 80L27 63L28 45L32 31L35 25L39 21L44 18L50 17L56 18L61 21L65 25L68 "
        "30L72 45L73 63L72 81L68 95L65 101L61 105L56 107Z"),
    "1": ("M57 123L74 123L74 3L57 3L56 16L53 21L46 22L26 22L26 35L57 35Z"),
    "2": ("M11 110L11 123L92 123L92 107L35 107L55 93L64 86L78 68L83 59L86 49L87 39L86 31L84 24L81 17L77 12L71 8L65 4L58 2L50 2L41 3L33 5L26 9L21 15L16 "
        "21L13 28L10 44L27 45L28 35L33 26L40 20L50 18L59 20L65 24L69 31L70 39L69 50L64 61L57 71L38 89Z"),
    "3": ("M50 124L60 124L68 122L75 118L82 114L87 109L91 102L93 95L94 87L92 76L86 68L78 62L68 58L79 52L86 42L87 33L86 27L84 21L81 15L71 7L58 2L51 2L35 "
        "4L23 11L19 16L15 22L13 29L12 36L29 37L29 33L32 26L38 21L41 19L45 18L54 18L58 19L65 22L69 28L70 31L70 40L68 44L65 47L58 51L44 53L44 67L63 "
        "69L71 74L76 82L77 87L75 96L70 103L62 107L51 108L45 108L35 105L28 99L24 90L23 85L7 86L8 94L10 102L14 108L19 114L25 118L32 122L41 124Z"),
    "4": ("M60 123L77 123L77 95L96 95L96 79L77 79L77 3L62 3L4 81L4 95L60 95ZM22 79L60 26L60 79Z"),
    "5": ("M50 125L59 124L67 121L74 117L81 112L86 105L89 98L92 90L93 82L92 74L90 66L86 59L81 53L76 48L69 45L61 42L47 42L39 44L31 49L36 19L87 19L87 3L22 "
        "3L11 65L27 70L34 62L40 59L47 57L56 58L61 59L69 64L71 68L74 77L74 87L71 96L65 103L55 108L44 108L36 105L29 98L27 95L24 86L8 89L13 103L22 "
        "114L35 122Z"),
    "6": ("M70 3L50 3L14 62L9 75L8 84L9 92L11 100L15 107L20 113L27 118L34 121L42 124L50 125L59 124L67 121L74 118L80 113L86 107L89 100L92 92L93 84L92 "
        "76L90 68L86 61L81 55L75 51L69 47L61 45L51 44L43 46ZM50 59L60 60L68 66L74 74L76 84L74 94L68 102L60 107L50 109L41 107L33 102L27 94L25 84L27 "
        "74L33 66L41 60Z"),
    "7": ("M20 123L39 123L94 16L94 3L8 3L8 19L74 19Z"),
    "8": ("M50 125L66 122L80 115L85 110L89 104L92 97L93 88L92 78L88 70L82 63L73 58L81 51L86 42L87 35L86 27L84 21L80 15L71 7L58 2L50 1L37 4L31 6L20 "
        "15L17 20L15 27L14 34L15 42L19 51L27 58L19 63L13 70L9 78L8 88L8 97L11 104L15 110L21 115L34 122ZM50 109L40 107L32 103L26 96L24 87L26 77L32 "
        "70L40 66L50 64L61 66L69 70L74 77L76 87L74 96L68 103L60 107ZM51 53L42 52L36 48L32 43L31 35L32 28L36 22L43 19L50 17L58 19L65 23L69 28L70 36L69 "
        "43L64 48L58 52Z"),
    "9": ("M31 123L50 123L86 64L92 51L93 42L92 34L89 26L85 19L80 13L74 8L66 5L59 2L50 1L42 2L34 5L26 8L20 13L15 19L11 26L9 34L8 42L8 50L11 58L14 65L19 "
        "71L25 75L32 79L40 81L49 82L58 80ZM50 67L40 66L32 60L27 52L25 42L27 32L32 24L40 19L50 17L60 19L68 24L73 32L75 42L73 52L68 60L60 66Z"),
    ":": ("M0 63L19 63L19 42L0 42ZM0 123L19 123L19 102L0 102Z"),
    ".": ("M0 123L19 123L19 102L0 102Z"),
    "k": ("M58 123L78 123L43 70L73 38L52 38L17 74L17 3L0 3L0 123L17 123L17 96L31 81Z"),
    "W": ("M36 123L53 123L80 35L107 123L124 123L160 3L141 3L115 96L89 10L71 10L46 96L19 3L0 3Z"),
}
UNITS = {"%": "M9 100L19 100L83 0L73 0ZM71 101L80 99L86 94L91 87L93 78L91 69L86 62L79 57L71 55L62 57L55 62L51 69L49 78L51 88L55 95L62 100ZM71 92L62 88L59 78L62 68L71 65L80 68L83 78L80 88ZM22 45L31 43L37 38L42 31L44 22L42 13L37 5L30 1L22 -1L13 0L6 5L2 12L0 22L2 31L6 38L13 43ZM22 35L13 32L9 22L13 12L22 8L30 12L34 22L31 31Z",
         "h": "M0 100L14 100L14 60L18 47L28 41L38 41L46 47L49 58L49 100L63 100L63 55L60 43L52 33L41 29L30 29L19 34L14 41L14 0L0 0Z",
         "°": "M21 40L29 38L36 34L40 27L42 19L40 11L36 5L29 0L21 -1L13 0L7 5L2 11L0 19L2 27L7 34L13 38ZM21 30L13 27L10 19L13 11L21 8L29 11L32 19L29 27Z"}
WORDS = {        # a word of Hanken Grotesk Medium: its width and outline, a capital 60 high, straight cuts on whole numbers
    "at": (70, ("M30 60L37 60L37 33L35 24L30 19L23 17L7 20L1 24L6 30L14 25L21 24L27 28L29 35L13 35L5 37L0 44L1 53L7 59L16 61L23 59L29 54ZM29 42L27 49L22 "
        "53L13 53L9 50L9 45L12 42ZM63 61L70 60L70 53L64 54L61 51L60 24L70 24L70 18L60 18L60 2L52 7L52 18L44 18L44 24L52 24L53 54L57 59Z")),
    "aus": (127, ("M30 60L37 60L37 33L35 24L30 19L23 17L7 20L1 24L6 30L14 25L21 24L27 28L29 35L13 35L5 37L0 44L1 53L7 59L16 61L23 59L29 54ZM29 42L27 49L22 "
        "53L13 53L9 50L9 45L12 42ZM63 61L70 59L76 55L76 60L84 60L84 18L76 18L74 47L70 52L65 53L60 52L57 47L56 18L48 18L49 51L54 58ZM110 61L122 57L127 "
        "47L125 41L122 37L103 30L103 26L107 24L114 24L120 29L125 25L119 19L110 17L104 18L97 22L95 32L99 38L117 44L118 50L114 53L108 54L103 52L98 "
        "47L93 52L99 58Z")),
    "Bedroom": (343, ("M0 60L31 59L37 55L41 50L42 43L40 35L32 28L38 21L39 12L36 6L31 2L24 0L0 0ZM22 52L9 52L9 33L26 33L32 37L33 42L32 48ZM21 25L9 25L9 8L22 8L29 "
        "11L30 16L29 21ZM70 61L79 59L87 54L82 48L75 53L66 52L60 48L58 41L88 41L89 38L87 30L84 23L78 19L69 17L61 19L55 24L51 31L50 39L51 47L55 54L61 "
        "59ZM80 35L58 35L61 27L70 24L78 27ZM115 61L123 59L128 54L128 60L137 60L137 0L128 0L128 24L121 18L111 17L102 23L98 30L96 39L99 51L108 59ZM117 "
        "53L108 49L105 39L108 28L117 25L126 28L129 39L126 49ZM149 60L157 60L157 36L159 29L166 25L173 26L177 19L166 17L157 24L157 18L149 18ZM203 "
        "61L211 59L218 55L222 48L224 39L222 30L218 23L211 18L203 17L195 18L188 23L184 30L182 39L184 48L188 55L195 59ZM203 53L194 49L191 39L194 28L203 "
        "24L212 28L215 39L212 49ZM253 61L261 59L267 55L272 48L273 39L272 30L267 23L261 18L253 17L244 18L237 23L233 30L232 39L233 48L238 55L244 "
        "59ZM253 53L243 49L240 39L243 28L253 24L262 28L265 39L262 49ZM283 60L292 60L292 32L295 26L301 24L306 26L309 30L309 60L318 60L318 32L321 "
        "26L327 24L332 26L335 31L335 60L343 60L343 31L340 22L336 18L327 17L320 20L316 24L311 19L304 17L297 18L292 24L292 18L283 18Z")),
    "bis": (101, ("M21 61L29 59L37 51L40 39L39 30L35 23L25 17L15 18L8 24L8 0L0 0L0 60L8 60L8 54L14 59ZM20 53L11 49L8 39L11 28L20 25L28 28L32 39L28 49ZM50 60L58 "
        "60L58 18L50 18ZM49 10L59 10L59 0L49 0ZM84 61L96 57L101 47L99 41L96 37L77 30L77 26L81 24L88 24L94 29L99 25L93 19L84 17L78 18L71 22L69 32L73 "
        "38L91 44L92 50L88 53L82 54L77 52L72 47L67 52L73 58Z")),
    "charge": (258, ("M20 61L31 58L37 49L30 46L23 53L17 53L13 51L8 42L11 29L20 24L26 26L30 32L38 29L31 20L20 17L11 19L5 23L1 30L0 39L1 47L5 54L11 59ZM47 60L55 "
        "60L56 32L59 26L65 24L71 26L74 31L74 60L83 60L83 33L81 23L77 19L68 17L61 19L55 24L55 0L47 0ZM122 60L130 60L130 33L127 24L122 19L116 17L99 "
        "20L93 24L99 30L106 25L113 24L120 28L121 35L105 35L97 37L93 44L93 53L99 59L108 61L116 59L121 54ZM121 42L119 49L114 53L106 53L101 50L101 "
        "45L104 42ZM141 60L149 60L149 36L152 29L158 25L165 26L169 19L158 17L149 24L149 18L141 18ZM194 78L202 78L209 73L212 69L212 63L206 57L185 "
        "52L183 48L184 45L192 47L199 46L207 41L209 32L207 25L214 20L210 14L203 20L195 17L186 18L179 23L176 29L176 36L180 42L176 47L175 52L181 59L174 "
        "63L174 68L177 73L182 76ZM193 40L186 38L184 32L186 26L193 24L199 26L201 32L199 38ZM186 60L201 63L203 65L204 68L198 72L185 71L182 66ZM239 "
        "61L248 59L256 54L251 48L244 53L235 52L229 48L227 41L257 41L258 38L256 30L253 23L247 19L238 17L230 19L224 24L220 31L219 39L220 47L224 54L230 "
        "59ZM249 35L227 35L230 27L239 24L247 27Z")),
    "ein": (105, ("M20 61L29 59L37 54L32 48L25 53L16 52L10 48L8 41L38 41L39 38L37 30L34 23L28 19L19 17L11 19L5 24L1 31L0 39L1 47L5 54L11 59ZM31 35L8 35L11 "
        "27L20 24L28 27ZM48 60L57 60L57 18L48 18ZM48 10L57 10L57 0L48 0ZM68 60L77 60L78 32L81 26L87 24L93 26L96 31L96 60L105 60L104 29L99 19L86 17L77 "
        "24L77 18L68 18Z")),
    "erwartet": (329, ("M20 61L29 59L37 54L32 48L25 53L16 52L10 48L8 41L38 41L39 38L37 30L34 23L28 19L19 17L11 19L5 24L1 31L0 39L1 47L5 54L11 59ZM31 35L8 35L11 "
        "27L20 24L28 27ZM48 60L57 60L57 36L59 29L66 25L72 26L76 19L65 17L57 24L57 18L48 18ZM93 60L101 60L110 29L120 60L128 60L140 18L131 18L123 "
        "47L114 18L107 18L97 47L89 18L80 18ZM176 60L184 60L184 33L181 24L177 19L170 17L154 20L148 24L153 30L160 25L168 24L174 28L175 35L160 35L152 "
        "37L147 44L148 53L153 59L162 61L170 59L176 54ZM175 42L173 49L168 53L160 53L156 50L155 45L159 42ZM195 60L204 60L204 36L206 29L212 25L219 "
        "26L223 19L212 17L204 24L204 18L195 18ZM245 61L252 60L252 53L246 54L243 51L243 24L252 24L252 18L243 18L243 2L234 7L234 18L226 18L226 24L234 "
        "24L235 54L239 59ZM279 61L289 59L296 54L291 48L284 53L275 52L270 48L268 41L298 41L298 38L297 30L293 23L287 19L279 17L270 19L264 24L260 31L259 "
        "39L260 47L264 54L270 59ZM290 35L267 35L271 27L279 24L287 27ZM322 61L329 60L329 53L323 54L320 51L320 24L329 24L329 18L320 18L320 2L311 7L311 "
        "18L303 18L303 24L311 24L312 54L316 59Z")),
    "expected": (350, ("M20 61L29 59L37 54L32 48L25 53L16 52L10 48L8 41L38 41L39 38L37 30L34 23L28 19L19 17L11 19L5 24L1 31L0 39L1 47L5 54L11 59ZM31 35L8 35L11 "
        "27L20 24L28 27ZM45 60L55 60L65 44L76 60L86 60L71 39L86 18L76 18L65 33L55 18L45 18L60 39ZM94 78L102 78L102 54L108 59L115 61L126 57L131 52L134 "
        "44L134 34L129 23L123 18L111 17L102 23L102 18L94 18ZM113 53L105 49L101 39L105 29L113 25L122 29L126 39L122 49ZM162 61L171 59L179 54L174 48L167 "
        "53L158 52L152 48L150 41L180 41L181 38L180 30L176 23L170 19L161 17L153 19L147 24L143 31L142 39L143 47L147 54L153 59ZM173 35L150 35L154 27L162 "
        "24L170 27ZM208 61L219 58L226 49L219 46L212 53L206 53L201 51L197 42L200 29L208 24L215 26L219 32L226 29L219 20L208 17L200 19L194 23L190 30L188 "
        "39L190 47L194 54L200 59ZM250 61L257 60L257 53L251 54L248 51L247 24L257 24L257 18L247 18L247 2L238 7L238 18L230 18L230 24L238 24L239 54L243 "
        "59ZM284 61L293 59L301 54L296 48L289 53L279 52L274 48L272 41L302 41L302 38L301 30L298 23L292 19L283 17L274 19L268 24L265 31L263 39L265 47L268 "
        "54L275 59ZM294 35L272 35L275 27L283 24L291 27ZM329 61L336 59L342 54L342 60L350 60L350 0L342 0L342 24L335 18L325 17L315 23L311 30L310 39L313 "
        "51L321 59ZM331 53L322 49L318 39L322 28L331 25L339 28L343 39L339 49Z")),
    "Fenster": (288, ("M0 60L9 60L9 33L36 33L36 25L9 25L9 8L40 8L40 0L0 0ZM67 61L76 59L84 54L79 48L72 53L62 52L57 48L55 41L85 41L85 38L84 30L80 23L74 19L66 17L57 "
        "19L51 24L48 31L46 39L48 47L51 54L58 59ZM77 35L55 35L58 27L66 24L74 27ZM95 60L103 60L104 32L107 26L114 24L119 26L122 31L123 60L131 60L131 "
        "29L125 19L112 17L103 24L103 18L95 18ZM157 61L169 57L173 47L172 41L168 37L149 30L149 26L153 24L161 24L166 29L172 25L165 19L156 17L150 18L144 "
        "22L141 32L146 38L163 44L164 50L160 53L155 54L149 52L145 47L139 52L146 58ZM198 61L205 60L205 53L199 54L196 51L195 24L205 24L205 18L195 18L195 "
        "2L186 7L186 18L178 18L178 24L186 24L187 54L191 59ZM232 61L241 59L249 54L244 48L237 53L227 52L222 48L220 41L250 41L250 38L249 30L245 23L239 "
        "19L231 17L222 19L216 24L213 31L211 39L213 47L216 54L223 59ZM242 35L220 35L223 27L231 24L239 27ZM260 60L268 60L268 36L271 29L277 25L284 "
        "26L288 19L277 17L268 24L268 18L260 18Z")),
    "from": (180, ("M8 60L17 60L17 24L26 24L26 18L17 18L17 11L19 7L26 7L29 1L26 0L14 1L9 6L8 18L0 18L0 24L8 24ZM34 60L43 60L43 36L45 29L51 25L58 26L62 19L51 "
        "17L43 24L43 18L34 18ZM89 61L97 59L103 55L108 48L109 39L108 30L103 23L97 18L89 17L80 18L73 23L69 30L68 39L69 48L74 55L80 59ZM89 53L79 49L76 "
        "39L79 28L89 24L98 28L101 39L98 49ZM119 60L128 60L128 32L131 26L137 24L142 26L145 30L145 60L154 60L154 32L157 26L163 24L168 26L171 31L171 "
        "60L180 60L179 31L176 22L172 18L163 17L156 20L152 24L147 19L140 17L133 18L128 24L128 18L119 18Z")),
    "full": (120, ("M8 60L17 60L17 24L26 24L26 18L17 18L17 11L19 7L26 7L29 1L26 0L14 1L9 6L8 18L0 18L0 24L8 24ZM49 61L56 59L61 55L61 60L70 60L70 18L61 18L60 "
        "47L56 52L51 53L45 52L42 47L42 18L34 18L35 51L40 58ZM91 61L97 59L97 52L92 53L90 50L90 0L81 0L82 53L84 58ZM114 61L120 59L120 52L115 53L113 "
        "50L113 0L105 0L105 53L107 58Z")),
    "grid": (140, ("M19 78L27 78L35 73L37 69L37 63L32 57L11 52L8 48L10 45L17 47L25 46L32 41L35 32L33 25L39 20L35 14L28 20L21 17L11 18L4 23L2 29L2 36L5 42L1 47L0 "
        "52L6 59L0 63L0 68L2 73L8 76ZM18 40L12 38L10 32L12 26L18 24L24 26L26 32L24 38ZM11 60L26 63L29 65L29 68L23 72L11 71L7 66ZM46 60L55 60L55 36L57 "
        "29L64 25L70 26L75 19L63 17L55 24L55 18L46 18ZM82 60L90 60L90 18L82 18ZM81 10L91 10L91 0L81 0ZM119 61L126 59L132 54L132 60L140 60L140 0L132 "
        "0L132 24L125 18L115 17L105 23L101 30L100 39L103 51L111 59ZM121 53L112 49L108 39L112 28L121 25L129 28L133 39L129 49Z")),
    "halten": (230, ("M0 60L8 60L9 32L13 26L19 24L24 26L27 31L28 60L36 60L36 33L34 23L30 19L21 17L14 19L8 24L8 0L0 0ZM75 60L83 60L83 33L80 24L76 19L69 17L53 20L47 "
        "24L52 30L59 25L67 24L73 28L74 35L59 35L51 37L46 44L47 53L52 59L61 61L69 59L75 54ZM74 42L72 49L67 53L59 53L55 50L54 45L58 42ZM103 61L109 "
        "59L109 52L104 53L102 50L102 0L94 0L94 53L97 58ZM132 61L139 60L139 53L133 54L130 51L129 24L139 24L139 18L129 18L129 2L121 7L121 18L112 18L112 "
        "24L121 24L122 54L126 59ZM166 61L175 59L183 54L178 48L171 53L161 52L156 48L154 41L184 41L184 38L183 30L180 23L174 19L165 17L157 19L150 24L147 "
        "31L146 39L147 47L151 54L157 59ZM176 35L154 35L157 27L165 24L174 27ZM194 60L203 60L203 32L207 26L213 24L219 26L221 31L222 60L230 60L230 "
        "29L224 19L212 17L203 24L203 18L194 18Z")),
    "heute": (209, ("M0 60L8 60L9 32L13 26L19 24L24 26L27 31L28 60L36 60L36 33L34 23L30 19L21 17L14 19L8 24L8 0L0 0ZM66 61L75 59L83 54L78 48L71 53L61 52L56 48L54 "
        "41L84 41L84 38L83 30L80 23L74 19L65 17L56 19L50 24L47 31L45 39L47 47L50 54L57 59ZM76 35L54 35L57 27L65 24L73 27ZM108 61L116 59L121 55L121 "
        "60L130 60L130 18L121 18L120 47L116 52L111 53L105 52L102 47L102 18L93 18L94 51L99 58ZM156 61L163 60L163 53L157 54L154 51L154 24L163 24L163 "
        "18L154 18L154 2L145 7L145 18L137 18L137 24L145 24L146 54L150 59ZM190 61L200 59L207 54L202 48L195 53L186 52L181 48L178 41L208 41L209 38L208 "
        "30L204 23L198 19L189 17L181 19L175 24L171 31L170 39L171 47L175 54L181 59ZM201 35L178 35L182 27L190 24L198 27Z")),
    "hold": (159, ("M0 60L8 60L9 32L13 26L19 24L24 26L27 31L28 60L36 60L36 33L34 23L30 19L21 17L14 19L8 24L8 0L0 0ZM66 61L75 59L81 55L86 48L87 39L86 30L81 23L75 "
        "18L66 17L58 18L51 23L47 30L45 39L47 48L51 55L58 59ZM66 53L57 49L54 39L57 28L66 24L75 28L79 39L75 49ZM106 61L112 59L112 52L107 53L105 50L105 "
        "0L97 0L97 53L99 58ZM137 61L145 59L150 54L150 60L159 60L159 0L150 0L150 24L143 18L133 17L124 23L120 30L118 39L121 51L129 59ZM139 53L130 "
        "49L127 39L130 28L139 25L148 28L151 39L148 49Z")),
    "jetzt": (167, ("M7 78L14 76L16 70L16 18L8 18L8 67L6 70L0 70L0 77ZM7 10L17 10L17 0L7 0ZM46 61L55 59L63 54L58 48L51 53L41 52L36 48L34 41L64 41L65 38L63 30L60 "
        "23L54 19L45 17L37 19L31 24L27 31L26 39L27 47L31 54L37 59ZM56 35L34 35L37 27L46 24L54 27ZM89 61L96 60L96 53L90 54L87 51L86 24L96 24L96 18L86 "
        "18L86 2L78 7L78 18L69 18L69 24L78 24L79 54L83 59ZM102 60L136 60L136 53L113 53L136 24L136 18L103 18L103 24L126 24L102 54ZM160 61L167 60L167 "
        "53L161 54L158 51L157 24L167 24L167 18L157 18L157 2L149 7L149 18L140 18L140 24L149 24L150 54L154 59Z")),
    "Kitchen": (281, ("M0 60L9 60L9 39L19 30L38 60L48 60L25 23L48 0L36 0L9 28L9 0L0 0ZM55 60L64 60L64 18L55 18ZM55 10L64 10L64 0L55 0ZM90 61L97 60L97 53L91 54L88 "
        "51L87 24L97 24L97 18L87 18L87 2L79 7L79 18L70 18L70 24L79 24L80 54L84 59ZM124 61L134 58L141 49L134 46L127 53L121 53L116 51L112 42L115 29L124 "
        "24L130 26L134 32L141 29L135 20L124 17L115 19L109 23L105 30L104 39L105 47L109 54L115 59ZM150 60L159 60L160 32L163 26L169 24L175 26L178 31L178 "
        "60L187 60L187 33L184 23L181 19L172 17L164 19L159 24L159 0L150 0ZM216 61L226 59L233 54L228 48L221 53L212 52L207 48L204 41L234 41L235 38L234 "
        "30L230 23L224 19L215 17L207 19L201 24L197 31L196 39L197 47L201 54L207 59ZM227 35L204 35L208 27L216 24L224 27ZM244 60L253 60L254 32L257 "
        "26L263 24L269 26L272 31L272 60L281 60L280 29L275 19L262 17L253 24L253 18L244 18Z")),
    "Küche": (232, ("M0 60L9 60L9 39L19 30L38 60L48 60L25 23L48 0L36 0L9 28L9 0L0 0ZM70 61L77 59L83 55L83 60L91 60L91 18L83 18L81 47L77 52L72 53L67 52L64 47L63 "
        "18L55 18L56 51L61 58ZM60 10L69 10L69 0L60 0ZM76 10L86 10L86 0L76 0ZM121 61L132 58L138 49L131 46L125 53L118 53L114 51L110 42L112 29L121 "
        "24L127 26L131 32L139 29L132 20L121 17L112 19L106 23L102 30L101 39L102 47L106 54L112 59ZM148 60L156 60L157 32L160 26L167 24L172 26L175 31L175 "
        "60L184 60L184 33L182 23L178 19L169 17L162 19L156 24L156 0L148 0ZM213 61L223 59L231 54L225 48L219 53L209 52L204 48L202 41L232 41L232 38L231 "
        "30L227 23L221 19L213 17L204 19L198 24L194 31L193 39L194 47L198 54L204 59ZM224 35L202 35L205 27L213 24L221 27Z")),
    "laden": (203, ("M9 61L15 59L15 52L10 53L8 50L8 0L0 0L0 53L2 58ZM51 60L58 60L58 33L56 24L51 19L45 17L28 20L22 24L27 30L35 25L42 24L49 28L50 35L34 35L26 37L21 "
        "44L22 53L28 59L37 61L45 59L50 54ZM50 42L48 49L43 53L35 53L30 50L30 45L33 42ZM87 61L94 59L100 54L100 60L108 60L108 0L100 0L100 24L93 18L83 "
        "17L73 23L69 30L68 39L71 51L79 59ZM88 53L80 49L76 39L80 28L88 25L97 28L100 39L97 49ZM138 61L147 59L155 54L150 48L143 53L134 52L128 48L126 "
        "41L156 41L157 38L155 30L152 23L146 19L137 17L129 19L123 24L119 31L118 39L119 47L123 54L129 59ZM149 35L126 35L129 27L138 24L146 27ZM166 "
        "60L175 60L176 32L179 26L185 24L191 26L194 31L194 60L203 60L202 29L197 19L184 17L175 24L175 18L166 18Z")),
    "Living": (213, ("M0 60L36 60L36 52L9 52L9 0L0 0ZM43 60L51 60L51 18L43 18ZM42 10L52 10L52 0L42 0ZM76 60L83 60L100 18L91 18L79 49L68 18L59 18ZM108 60L116 "
        "60L116 18L108 18ZM107 10L117 10L117 0L107 0ZM128 60L136 60L137 32L141 26L147 24L152 26L155 31L156 60L164 60L164 29L158 19L145 17L136 24L136 "
        "18L128 18ZM193 78L201 78L209 73L211 69L211 63L206 57L184 52L182 48L183 45L191 47L199 46L206 41L208 32L207 25L213 20L209 14L202 20L195 17L185 "
        "18L178 23L175 29L176 36L179 42L175 47L174 52L180 59L173 63L173 68L176 73L181 76ZM192 40L186 38L183 32L186 26L192 24L198 26L200 32L198 "
        "38ZM185 60L200 63L202 65L203 68L197 72L184 71L181 66Z")),
    "lock": (156, ("M9 61L15 59L15 52L10 53L8 50L8 0L0 0L0 53L2 58ZM42 61L50 59L57 55L61 48L63 39L61 30L57 23L50 18L42 17L34 18L27 23L23 30L21 39L23 48L27 55L34 "
        "59ZM42 53L33 49L29 39L33 28L42 24L51 28L54 39L51 49ZM90 61L101 58L108 49L101 46L94 53L88 53L83 51L79 42L82 29L90 24L97 26L101 32L108 29L101 "
        "20L90 17L82 19L76 23L72 30L71 39L72 47L76 54L82 59ZM146 60L156 60L139 33L154 18L143 18L126 36L126 0L117 0L117 60L126 60L126 46L133 39Z")),
    "locked": (249, ("M9 61L15 59L15 52L10 53L8 50L8 0L0 0L0 53L2 58ZM42 61L50 59L57 55L61 48L63 39L61 30L57 23L50 18L42 17L34 18L27 23L23 30L21 39L23 48L27 55L34 "
        "59ZM42 53L33 49L29 39L33 28L42 24L51 28L54 39L51 49ZM90 61L101 58L108 49L101 46L94 53L88 53L83 51L79 42L82 29L90 24L97 26L101 32L108 29L101 "
        "20L90 17L82 19L76 23L72 30L71 39L72 47L76 54L82 59ZM146 60L156 60L139 33L154 18L143 18L126 36L126 0L117 0L117 60L126 60L126 46L133 39ZM182 "
        "61L191 59L199 54L194 48L187 53L177 52L172 48L170 41L200 41L201 38L199 30L196 23L190 19L181 17L173 19L167 24L163 31L162 39L163 47L167 54L173 "
        "59ZM192 35L170 35L173 27L182 24L190 27ZM227 61L235 59L240 54L240 60L249 60L249 0L240 0L240 24L233 18L223 17L214 23L210 30L208 39L211 51L219 "
        "59ZM229 53L220 49L217 39L220 28L229 25L238 28L241 39L238 49Z")),
    "machen": (293, ("M0 60L8 60L9 32L12 26L18 24L23 26L25 30L26 60L34 60L35 32L38 26L44 24L49 26L51 31L52 60L60 60L60 31L57 22L52 18L43 17L37 20L33 24L28 19L20 "
        "17L14 18L8 24L8 18L0 18ZM99 60L107 60L107 33L104 24L100 19L93 17L77 20L71 24L76 30L83 25L91 24L97 28L99 35L83 35L75 37L70 44L71 53L76 59L86 "
        "61L93 59L99 54ZM99 42L97 49L91 53L83 53L79 50L78 45L82 42ZM136 61L147 58L154 49L146 46L140 53L133 53L129 51L125 42L127 29L136 24L143 26L147 "
        "32L154 29L147 20L136 17L128 19L121 23L118 30L116 39L118 47L121 54L128 59ZM163 60L171 60L172 32L176 26L182 24L187 26L190 31L191 60L199 60L199 "
        "33L197 23L193 19L184 17L177 19L171 24L171 0L163 0ZM229 61L238 59L246 54L241 48L234 53L224 52L219 48L217 41L247 41L247 38L246 30L243 23L237 "
        "19L228 17L219 19L213 24L210 31L209 39L210 47L213 54L220 59ZM239 35L217 35L220 27L228 24L236 27ZM257 60L266 60L266 32L270 26L276 24L281 "
        "26L284 31L285 60L293 60L293 29L287 19L274 17L266 24L266 18L257 18Z")),
    "mit": (113, ("M0 60L8 60L9 32L12 26L18 24L23 26L25 30L26 60L34 60L35 32L38 26L44 24L49 26L51 31L52 60L60 60L60 31L57 22L52 18L43 17L37 20L33 24L28 19L20 "
        "17L14 18L8 24L8 18L0 18ZM71 60L80 60L80 18L71 18ZM71 10L80 10L80 0L71 0ZM106 61L113 60L113 53L107 54L104 51L103 24L113 24L113 18L103 18L103 "
        "2L95 7L95 18L87 18L87 24L95 24L96 54L100 59Z")),
    "morgen": (284, ("M0 60L8 60L9 32L12 26L18 24L23 26L25 30L26 60L34 60L35 32L38 26L44 24L49 26L51 31L52 60L60 60L60 31L57 22L52 18L43 17L37 20L33 24L28 19L20 "
        "17L14 18L8 24L8 18L0 18ZM90 61L99 59L105 55L110 48L111 39L110 30L105 23L99 18L90 17L82 18L75 23L71 30L70 39L71 48L76 55L82 59ZM90 53L81 "
        "49L78 39L81 28L90 24L100 28L103 39L100 49ZM121 60L130 60L130 36L132 29L138 25L145 26L149 19L138 17L130 24L130 18L121 18ZM174 78L182 78L190 "
        "73L192 69L192 63L187 57L165 52L163 48L164 45L172 47L180 46L187 41L189 32L188 25L194 20L190 14L183 20L176 17L166 18L159 23L156 29L157 36L160 "
        "42L156 47L155 52L161 59L154 63L154 68L157 73L162 76ZM173 40L167 38L164 32L167 26L173 24L179 26L181 32L179 38ZM166 60L181 63L183 65L184 "
        "68L178 72L165 71L162 66ZM219 61L229 59L236 54L231 48L225 53L215 52L210 48L208 41L238 41L238 38L237 30L233 23L227 19L219 17L210 19L204 24L200 "
        "31L199 39L200 47L204 54L210 59ZM230 35L207 35L211 27L219 24L227 27ZM248 60L256 60L257 32L260 26L267 24L272 26L275 31L275 60L284 60L284 "
        "29L278 19L265 17L256 24L256 18L248 18Z")),
    "Netz": (167, ("M0 60L9 60L9 15L37 60L46 60L46 0L37 0L37 45L10 0L0 0ZM77 61L86 59L94 54L89 48L82 53L72 52L67 48L65 41L95 41L95 38L94 30L90 23L85 19L76 17L67 "
        "19L61 24L58 31L56 39L58 47L61 54L68 59ZM87 35L65 35L68 27L76 24L84 27ZM120 61L126 60L126 53L121 54L117 51L117 24L126 24L126 18L117 18L117 "
        "2L108 7L108 18L100 18L100 24L108 24L109 54L113 59ZM133 60L166 60L166 53L143 53L167 24L167 18L134 18L134 24L157 24L133 54Z")),
    "now": (154, ("M0 60L8 60L9 32L13 26L19 24L24 26L27 31L28 60L36 60L36 29L30 19L17 17L8 24L8 18L0 18ZM66 61L75 59L81 55L86 48L87 39L86 30L81 23L75 18L66 "
        "17L58 18L51 23L47 30L45 39L47 48L51 55L58 59ZM66 53L57 49L54 39L57 28L66 24L75 28L79 39L75 49ZM106 60L114 60L123 29L133 60L141 60L154 18L145 "
        "18L136 47L127 18L120 18L110 47L102 18L93 18Z")),
    "off": (104, ("M21 61L29 59L36 55L40 48L42 39L40 30L36 23L29 18L21 17L12 18L6 23L1 30L0 39L1 48L6 55L12 59ZM21 53L12 49L8 39L12 28L21 24L30 28L33 39L30 "
        "49ZM55 60L63 60L63 24L73 24L73 18L63 18L63 11L66 7L72 7L75 1L72 0L60 1L56 6L55 18L46 18L46 24L55 24ZM84 60L92 60L92 24L102 24L102 18L92 "
        "18L92 11L95 7L101 7L104 1L102 0L89 1L85 6L84 18L76 18L76 24L84 24Z")),
    "offen": (193, ("M21 61L29 59L36 55L40 48L42 39L40 30L36 23L29 18L21 17L12 18L6 23L1 30L0 39L1 48L6 55L12 59ZM21 53L12 49L8 39L12 28L21 24L30 28L33 39L30 "
        "49ZM55 60L63 60L63 24L73 24L73 18L63 18L63 11L66 7L72 7L75 1L72 0L60 1L56 6L55 18L46 18L46 24L55 24ZM84 60L92 60L92 24L102 24L102 18L92 "
        "18L92 11L95 7L101 7L104 1L102 0L89 1L85 6L84 18L76 18L76 24L84 24ZM128 61L137 59L145 54L140 48L133 53L123 52L118 48L116 41L146 41L146 38L145 "
        "30L142 23L136 19L127 17L119 19L113 24L109 31L108 39L109 47L113 54L119 59ZM138 35L116 35L119 27L128 24L136 27ZM156 60L165 60L165 32L169 "
        "26L175 24L181 26L184 31L184 60L193 60L192 29L186 19L174 17L165 24L165 18L156 18Z")),
    "on": (88, ("M21 61L29 59L36 55L40 48L42 39L40 30L36 23L29 18L21 17L12 18L6 23L1 30L0 39L1 48L6 55L12 59ZM21 53L12 49L8 39L12 28L21 24L30 28L33 39L30 "
        "49ZM51 60L60 60L61 32L64 26L70 24L76 26L79 31L79 60L88 60L87 29L82 19L69 17L60 24L60 18L51 18Z")),
    "open": (184, ("M21 61L29 59L36 55L40 48L42 39L40 30L36 23L29 18L21 17L12 18L6 23L1 30L0 39L1 48L6 55L12 59ZM21 53L12 49L8 39L12 28L21 24L30 28L33 39L30 "
        "49ZM51 78L60 78L60 54L65 59L73 61L83 57L89 52L91 44L91 34L87 23L81 18L69 17L60 23L60 18L51 18ZM71 53L62 49L59 39L62 29L71 25L80 29L83 39L80 "
        "49ZM120 61L129 59L137 54L132 48L125 53L115 52L110 48L108 41L138 41L138 38L137 30L134 23L128 19L119 17L110 19L104 24L101 31L100 39L101 47L105 "
        "54L111 59ZM130 35L108 35L111 27L119 24L127 27ZM148 60L157 60L157 32L161 26L167 24L172 26L175 31L176 60L184 60L184 29L178 19L165 17L157 "
        "24L157 18L148 18Z")),
    "rain": (138, ("M0 60L8 60L8 36L11 29L17 25L24 26L28 19L17 17L8 24L8 18L0 18ZM63 60L71 60L71 33L68 24L64 19L57 17L41 20L35 24L40 30L47 25L55 24L61 28L62 "
        "35L47 35L39 37L34 44L35 53L40 59L49 61L57 59L63 54ZM62 42L60 49L55 53L47 53L43 50L42 45L46 42ZM82 60L90 60L90 18L82 18ZM81 10L91 10L91 0L81 "
        "0ZM102 60L111 60L111 32L115 26L121 24L126 26L129 31L130 60L138 60L138 29L132 19L119 17L111 24L111 18L102 18Z")),
    "Regen": (226, ("M0 60L9 60L9 34L19 34L34 60L44 60L28 33L36 27L39 20L38 10L32 3L24 0L0 0ZM18 27L9 27L9 8L23 8L29 13L30 20L28 23ZM70 61L79 59L87 54L82 48L75 "
        "53L65 52L60 48L58 41L88 41L89 38L87 30L84 23L78 19L69 17L61 19L55 24L51 31L50 39L51 47L55 54L61 59ZM80 35L58 35L61 27L70 24L78 27ZM116 "
        "78L123 78L131 73L134 69L134 63L128 57L107 52L104 48L106 45L113 47L121 46L128 41L131 32L129 25L136 20L132 14L125 20L117 17L108 18L101 23L98 "
        "29L98 36L102 42L97 47L97 52L103 59L96 63L96 68L99 73L104 76ZM115 40L108 38L106 32L108 26L115 24L121 26L123 32L121 38ZM107 60L122 63L125 "
        "65L126 68L120 72L107 71L104 66ZM161 61L170 59L178 54L173 48L166 53L156 52L151 48L149 41L179 41L180 38L178 30L175 23L169 19L160 17L152 19L146 "
        "24L142 31L141 39L142 47L146 54L152 59ZM171 35L149 35L152 27L161 24L169 27ZM189 60L198 60L198 32L202 26L208 24L214 26L217 31L217 60L226 "
        "60L225 29L219 19L207 17L198 24L198 18L189 18Z")),
    "room": (195, ("M0 60L8 60L8 36L11 29L17 25L24 26L28 19L17 17L8 24L8 18L0 18ZM54 61L63 59L69 55L74 48L75 39L74 30L69 23L63 18L54 17L46 18L39 23L35 30L33 "
        "39L35 48L39 55L46 59ZM54 53L45 49L42 39L45 28L54 24L63 28L67 39L63 49ZM104 61L112 59L119 55L123 48L125 39L123 30L119 23L112 18L104 17L95 "
        "18L89 23L84 30L83 39L84 48L89 55L95 59ZM104 53L95 49L91 39L95 28L104 24L113 28L116 39L113 49ZM134 60L143 60L144 32L147 26L152 24L157 26L160 "
        "30L160 60L169 60L170 32L173 26L178 24L183 26L186 31L186 60L195 60L195 31L191 22L187 18L178 17L171 20L167 24L162 19L155 17L148 18L143 24L143 "
        "18L134 18Z")),
    "schalten": (320, ("M18 61L30 57L35 47L33 41L29 37L11 30L11 26L15 24L22 24L28 29L33 25L27 19L18 17L12 18L5 22L3 32L7 38L25 44L26 50L22 53L16 54L11 52L6 47L0 "
        "52L7 58ZM62 61L73 58L80 49L73 46L66 53L60 53L55 51L51 42L54 29L62 24L69 26L73 32L80 29L73 20L62 17L54 19L48 23L44 30L42 39L44 47L48 54L54 "
        "59ZM89 60L98 60L98 32L102 26L108 24L113 26L116 31L117 60L125 60L125 33L123 23L119 19L110 17L103 19L98 24L98 0L89 0ZM164 60L172 60L172 33L169 "
        "24L165 19L158 17L142 20L136 24L141 30L149 25L156 24L162 28L164 35L148 35L140 37L135 44L136 53L141 59L151 61L158 59L164 54ZM164 42L162 49L156 "
        "53L148 53L144 50L144 45L147 42ZM192 61L199 59L199 52L194 53L192 50L192 0L183 0L183 53L186 58ZM221 61L228 60L228 53L222 54L219 51L218 24L228 "
        "24L228 18L218 18L218 2L210 7L210 18L202 18L202 24L210 24L211 54L215 59ZM255 61L264 59L272 54L267 48L260 53L251 52L245 48L243 41L273 41L274 "
        "38L272 30L269 23L263 19L254 17L246 19L240 24L236 31L235 39L236 47L240 54L246 59ZM266 35L243 35L246 27L255 24L263 27ZM283 60L292 60L293 "
        "32L296 26L302 24L308 26L311 31L311 60L320 60L319 29L314 19L301 17L292 24L292 18L283 18Z")),
    "Schlaf": (238, ("M22 61L30 60L37 56L41 50L42 43L38 32L13 18L13 11L18 7L27 8L33 14L40 9L32 2L22 -1L9 3L5 8L4 18L11 28L32 38L33 42L33 48L27 53L20 53L12 49L9 "
        "41L0 43L2 51L7 56L14 60ZM70 61L81 58L87 49L80 46L73 53L67 53L63 51L58 42L61 29L70 24L76 26L80 32L87 29L81 20L70 17L61 19L55 23L51 30L50 "
        "39L51 47L55 54L61 59ZM96 60L105 60L106 32L109 26L115 24L121 26L124 31L124 60L133 60L133 33L130 23L127 19L118 17L110 19L105 24L105 0L96 "
        "0ZM153 61L159 59L159 52L154 53L152 50L152 0L144 0L144 53L146 58ZM195 60L203 60L203 33L200 24L195 19L189 17L172 20L166 24L172 30L179 25L186 "
        "24L193 28L194 35L178 35L171 37L166 44L166 53L172 59L181 61L189 59L194 54ZM194 42L192 49L187 53L179 53L174 50L174 45L177 42ZM217 60L226 "
        "60L226 24L235 24L235 18L226 18L226 11L228 7L235 7L238 1L235 0L223 1L218 6L217 18L209 18L209 24L217 24Z")),
    "Sonne": (233, ("M22 61L30 60L37 56L41 50L42 43L38 32L13 18L13 11L18 7L27 8L33 14L40 9L32 2L22 -1L9 3L5 8L4 18L11 28L32 38L33 42L33 48L27 53L20 53L12 49L9 "
        "41L0 43L2 51L7 56L14 60ZM71 61L79 59L86 55L90 48L92 39L90 30L86 23L79 18L71 17L62 18L56 23L51 30L50 39L51 48L56 55L62 59ZM71 53L62 49L58 "
        "39L62 28L71 24L80 28L83 39L80 49ZM101 60L110 60L110 32L114 26L120 24L126 26L129 31L129 60L138 60L137 29L131 19L119 17L110 24L110 18L101 "
        "18ZM149 60L157 60L158 32L162 26L168 24L173 26L176 31L177 60L185 60L185 29L179 19L166 17L157 24L157 18L149 18ZM215 61L224 59L232 54L227 "
        "48L220 53L210 52L205 48L203 41L233 41L233 38L232 30L229 23L223 19L214 17L205 19L199 24L196 31L194 39L196 47L199 54L206 59ZM225 35L203 35L206 "
        "27L214 24L222 27Z")),
    "spare": (214, ("M18 61L30 57L35 47L33 41L29 37L11 30L11 26L15 24L22 24L28 29L33 25L27 19L18 17L12 18L5 22L3 32L7 38L25 44L26 50L22 53L16 54L11 52L6 47L0 "
        "52L7 58ZM44 78L53 78L53 54L58 59L66 61L76 57L82 52L84 44L84 34L80 23L74 18L62 17L53 23L53 18L44 18ZM64 53L55 49L52 39L55 29L64 25L73 29L76 "
        "39L73 49ZM122 60L130 60L130 33L127 24L123 19L116 17L100 20L94 24L99 30L107 25L114 24L120 28L122 35L106 35L98 37L93 44L94 53L99 59L109 61L116 "
        "59L122 54ZM122 42L120 49L114 53L106 53L102 50L101 45L105 42ZM141 60L150 60L150 36L152 29L159 25L165 26L169 19L158 17L150 24L150 18L141 "
        "18ZM195 61L204 59L212 54L207 48L200 53L190 52L185 48L183 41L213 41L214 38L212 30L209 23L203 19L194 17L186 19L180 24L176 31L175 39L176 47L180 "
        "54L186 59ZM205 35L183 35L186 27L195 24L203 27Z")),
    "sun": (128, ("M18 61L30 57L35 47L33 41L29 37L11 30L11 26L15 24L22 24L28 29L33 25L27 19L18 17L12 18L5 22L3 32L7 38L25 44L26 50L22 53L16 54L11 52L6 47L0 "
        "52L7 58ZM59 61L66 59L72 55L72 60L80 60L80 18L72 18L70 47L66 52L61 53L56 52L53 47L52 18L44 18L45 51L50 58ZM92 60L101 60L101 32L105 26L111 "
        "24L116 26L119 31L120 60L128 60L128 29L122 19L109 17L101 24L101 18L92 18Z")),
    "the": (120, ("M20 61L26 60L26 53L21 54L17 51L17 24L26 24L26 18L17 18L17 2L8 7L8 18L0 18L0 24L8 24L9 54L13 59ZM35 60L44 60L44 32L48 26L54 24L60 26L63 31L63 "
        "60L72 60L72 33L69 23L65 19L57 17L49 19L44 24L44 0L35 0ZM101 61L110 59L118 54L113 48L106 53L97 52L91 48L89 41L119 41L120 38L118 30L115 23L109 "
        "19L100 17L92 19L86 24L82 31L81 39L82 47L86 54L92 59ZM111 35L89 35L92 27L101 24L109 27Z")),
    "to": (75, ("M20 61L26 60L26 53L21 54L17 51L17 24L26 24L26 18L17 18L17 2L8 7L8 18L0 18L0 24L8 24L9 54L13 59ZM54 61L63 59L69 55L73 48L75 39L73 30L69 23L63 "
        "18L54 17L46 18L39 23L35 30L33 39L35 48L39 55L46 59ZM54 53L45 49L42 39L45 28L54 24L63 28L67 39L63 49Z")),
    "today": (219, ("M20 61L26 60L26 53L21 54L17 51L17 24L26 24L26 18L17 18L17 2L8 7L8 18L0 18L0 24L8 24L9 54L13 59ZM54 61L63 59L69 55L73 48L75 39L73 30L69 23L63 "
        "18L54 17L46 18L39 23L35 30L33 39L35 48L39 55L46 59ZM54 53L45 49L42 39L45 28L54 24L63 28L67 39L63 49ZM102 61L109 59L115 54L115 60L123 60L123 "
        "0L115 0L115 24L108 18L98 17L88 23L84 30L83 39L86 51L94 59ZM103 53L95 49L91 39L95 28L103 25L112 28L116 39L112 49ZM163 60L170 60L170 33L168 "
        "24L163 19L157 17L140 20L134 24L139 30L147 25L154 24L160 28L162 35L146 35L138 37L133 44L134 53L140 59L149 61L157 59L162 54ZM162 42L160 49L155 "
        "53L146 53L142 50L142 45L145 42ZM186 77L195 77L219 18L210 18L198 49L187 18L177 18L194 58Z")),
    "tomorrow": (383, ("M20 61L26 60L26 53L21 54L17 51L17 24L26 24L26 18L17 18L17 2L8 7L8 18L0 18L0 24L8 24L9 54L13 59ZM54 61L63 59L69 55L73 48L75 39L73 30L69 23L63 "
        "18L54 17L46 18L39 23L35 30L33 39L35 48L39 55L46 59ZM54 53L45 49L42 39L45 28L54 24L63 28L67 39L63 49ZM85 60L93 60L94 32L97 26L103 24L108 "
        "26L110 30L111 60L119 60L120 32L123 26L128 24L134 26L136 31L137 60L145 60L145 31L142 22L137 18L128 17L122 20L118 24L113 19L105 17L98 18L93 "
        "24L93 18L85 18ZM175 61L184 59L190 55L195 48L196 39L195 30L190 23L184 18L175 17L167 18L160 23L156 30L154 39L156 48L160 55L167 59ZM175 53L166 "
        "49L163 39L166 28L175 24L184 28L188 39L184 49ZM206 60L214 60L215 36L217 29L223 25L230 26L234 19L223 17L214 24L214 18L206 18ZM241 60L250 "
        "60L250 36L252 29L259 25L266 26L270 19L259 17L250 24L250 18L241 18ZM296 61L304 59L311 55L315 48L317 39L315 30L311 23L304 18L296 17L288 18L281 "
        "23L277 30L275 39L277 48L281 55L288 59ZM296 53L287 49L284 39L287 28L296 24L305 28L308 39L305 49ZM336 60L343 60L353 29L363 60L370 60L383 "
        "18L374 18L366 47L357 18L349 18L340 47L332 18L323 18Z")),
    "turn": (155, ("M20 61L26 60L26 53L21 54L17 51L17 24L26 24L26 18L17 18L17 2L8 7L8 18L0 18L0 24L8 24L9 54L13 59ZM50 61L57 59L63 55L63 60L71 60L71 18L63 18L61 "
        "47L57 52L52 53L47 52L44 47L43 18L35 18L36 51L41 58ZM83 60L91 60L91 36L94 29L100 25L107 26L111 19L100 17L91 24L91 18L83 18ZM118 60L127 60L128 "
        "32L131 26L137 24L143 26L146 31L146 60L155 60L154 29L149 19L136 17L127 24L127 18L118 18Z")),
    "um": (109, ("M15 61L23 59L28 55L28 60L37 60L37 18L28 18L27 47L22 52L18 53L12 52L9 47L9 18L0 18L1 51L6 58ZM48 60L57 60L58 32L61 26L66 24L71 26L74 30L75 "
        "60L83 60L84 32L87 26L92 24L97 26L100 31L101 60L109 60L109 31L105 22L101 18L92 17L85 20L81 24L76 19L69 17L62 18L57 24L57 18L48 18Z")),
    "until": (162, ("M15 61L23 59L28 55L28 60L37 60L37 18L28 18L27 47L22 52L18 53L12 52L9 47L9 18L0 18L1 51L6 58ZM48 60L57 60L58 32L61 26L67 24L73 26L76 31L76 "
        "60L85 60L85 29L79 19L66 17L57 24L57 18L48 18ZM111 61L118 60L118 53L112 54L109 51L108 24L118 24L118 18L108 18L108 2L100 7L100 18L91 18L91 "
        "24L100 24L100 54L104 59ZM126 60L135 60L135 18L126 18ZM126 10L135 10L135 0L126 0ZM155 61L162 59L162 52L157 53L155 50L155 0L146 0L146 53L149 "
        "58Z")),
    "voll": (137, ("M17 60L24 60L41 18L32 18L21 49L9 18L0 18ZM68 61L76 59L83 55L87 48L89 39L87 30L83 23L76 18L68 17L60 18L53 23L49 30L47 39L49 48L53 55L60 "
        "59ZM68 53L59 49L56 39L59 28L68 24L77 28L80 39L77 49ZM108 61L114 59L114 52L109 53L107 50L107 0L98 0L99 53L101 58ZM131 61L137 59L137 52L132 "
        "53L130 50L130 0L122 0L122 53L124 58Z")),
    "vom": (159, ("M17 60L24 60L41 18L32 18L21 49L9 18L0 18ZM68 61L76 59L83 55L87 48L89 39L87 30L83 23L76 18L68 17L60 18L53 23L49 30L47 39L49 48L53 55L60 "
        "59ZM68 53L59 49L56 39L59 28L68 24L77 28L80 39L77 49ZM99 60L107 60L108 32L111 26L117 24L121 26L124 30L125 60L133 60L134 32L137 26L142 24L148 "
        "26L150 31L151 60L159 60L159 31L156 22L151 18L142 17L135 20L132 24L126 19L119 17L112 18L107 24L107 18L99 18Z")),
    "window": (292, ("M13 60L21 60L30 29L40 60L48 60L60 18L51 18L43 47L34 18L27 18L17 47L9 18L0 18ZM68 60L77 60L77 18L68 18ZM68 10L77 10L77 0L68 0ZM88 60L97 60L98 "
        "32L101 26L107 24L113 26L116 31L116 60L125 60L124 29L119 19L106 17L97 24L97 18L88 18ZM153 61L160 59L166 54L166 60L174 60L174 0L166 0L166 "
        "24L159 18L149 17L140 23L135 30L134 39L137 51L145 59ZM155 53L146 49L143 39L146 28L155 25L163 28L167 39L163 49ZM205 61L213 59L220 55L224 "
        "48L226 39L224 30L220 23L213 18L205 17L197 18L190 23L186 30L184 39L186 48L190 55L197 59ZM205 53L196 49L193 39L196 28L205 24L214 28L218 39L214 "
        "49ZM245 60L252 60L262 29L272 60L279 60L292 18L283 18L275 47L266 18L258 18L249 47L241 18L232 18Z")),
    "with": (155, ("M13 60L21 60L30 29L40 60L48 60L60 18L51 18L43 47L34 18L27 18L17 47L9 18L0 18ZM68 60L77 60L77 18L68 18ZM68 10L77 10L77 0L68 0ZM103 61L110 "
        "60L110 53L104 54L101 51L100 24L110 24L110 18L100 18L100 2L92 7L92 18L83 18L83 24L92 24L93 54L97 59ZM119 60L127 60L128 32L131 26L138 24L143 "
        "26L146 31L147 60L155 60L155 33L153 23L149 19L140 17L133 19L127 24L127 0L119 0Z")),
    "Wohn": (220, ("M17 60L26 60L40 16L53 60L62 60L79 0L70 0L57 47L44 3L35 3L22 47L9 0L0 0ZM106 61L114 59L121 55L125 48L127 39L125 30L121 23L114 18L106 17L97 "
        "18L91 23L86 30L85 39L86 48L91 55L97 59ZM106 53L97 49L93 39L97 28L106 24L115 28L118 39L115 49ZM136 60L145 60L146 32L149 26L155 24L161 26L164 "
        "31L164 60L173 60L173 33L170 23L167 19L158 17L150 19L145 24L145 0L136 0ZM184 60L192 60L193 32L197 26L203 24L208 26L211 31L212 60L220 60L220 "
        "29L214 19L201 17L192 24L192 18L184 18Z")),
    "zimmer": (282, ("M0 60L34 60L34 53L11 53L34 24L34 18L1 18L1 24L24 24L0 54ZM43 60L52 60L52 18L43 18ZM43 10L52 10L52 0L43 0ZM63 60L72 60L73 32L76 26L81 24L86 "
        "26L89 30L90 60L98 60L99 32L102 26L107 24L112 26L115 31L116 60L124 60L124 31L120 22L116 18L107 17L100 20L96 24L91 19L84 17L77 18L72 24L72 "
        "18L63 18ZM135 60L144 60L144 32L147 26L153 24L158 26L161 30L161 60L170 60L170 32L173 26L179 24L184 26L187 31L187 60L196 60L195 31L192 22L188 "
        "18L179 17L172 20L168 24L163 19L156 17L149 18L144 24L144 18L135 18ZM225 61L234 59L242 54L237 48L230 53L221 52L215 48L213 41L243 41L244 38L242 "
        "30L239 23L233 19L224 17L216 19L210 24L206 31L205 39L206 47L210 54L216 59ZM236 35L213 35L216 27L225 24L233 27ZM253 60L262 60L262 36L264 "
        "29L271 25L277 26L282 19L270 17L262 24L262 18L253 18Z")),
    "zu": (79, ("M0 60L34 60L34 53L11 53L34 24L34 18L1 18L1 24L24 24L0 54ZM58 61L65 59L71 55L71 60L79 60L79 18L71 18L69 47L65 52L60 53L55 52L52 47L51 18L43 "
        "18L44 51L49 58Z")),
    "öffnet": (225, ("M21 61L29 59L36 55L40 48L42 39L40 30L36 23L29 18L21 17L12 18L6 23L1 30L0 39L1 48L6 55L12 59ZM21 53L12 49L8 39L12 28L21 24L30 28L33 39L30 "
        "49ZM8 10L17 10L17 0L8 0ZM24 10L34 10L34 0L24 0ZM55 60L63 60L63 24L73 24L73 18L63 18L63 11L66 7L72 7L75 1L72 0L60 1L56 6L55 18L46 18L46 24L55 "
        "24ZM84 60L92 60L92 24L102 24L102 18L92 18L92 11L95 7L101 7L104 1L102 0L89 1L85 6L84 18L76 18L76 24L84 24ZM110 60L118 60L119 32L122 26L129 "
        "24L134 26L137 31L138 60L146 60L146 29L140 19L127 17L118 24L118 18L110 18ZM176 61L185 59L193 54L188 48L181 53L171 52L166 48L164 41L194 41L194 "
        "38L193 30L189 23L183 19L175 17L166 19L160 24L157 31L155 39L157 47L160 54L167 59ZM186 35L164 35L167 27L175 24L183 27ZM219 61L225 60L225 "
        "53L220 54L216 51L216 24L225 24L225 18L216 18L216 2L207 7L207 18L199 18L199 24L207 24L208 54L212 59Z")),
    "übrig": (192, ("M15 61L23 59L28 55L28 60L37 60L37 18L28 18L27 47L22 52L18 53L12 52L9 47L9 18L0 18L1 51L6 58ZM6 10L15 10L15 0L6 0ZM22 10L31 10L31 0L22 0ZM70 "
        "61L78 59L86 51L89 39L87 30L83 23L74 17L64 18L57 24L57 0L48 0L48 60L57 60L57 54L62 59ZM68 53L59 49L56 39L59 28L68 25L77 28L80 39L77 49ZM99 "
        "60L107 60L107 36L110 29L116 25L123 26L127 19L116 17L107 24L107 18L99 18ZM134 60L143 60L143 18L134 18ZM134 10L143 10L143 0L134 0ZM172 78L179 "
        "78L187 73L190 69L190 63L184 57L163 52L160 48L162 45L169 47L177 46L184 41L187 32L185 25L192 20L187 14L181 20L173 17L164 18L156 23L154 29L154 "
        "36L158 42L153 47L153 52L159 59L152 63L152 68L155 73L160 76ZM170 40L164 38L162 32L164 26L170 24L176 26L179 32L177 38ZM163 60L178 63L181 "
        "65L182 68L176 72L163 71L160 66Z")),
}
PHRASES = {      # English and German, each word where it stands
    "spare": (((0, "to"), (104, "spare")), ((0, "übrig"),)),
    "grid": (((0, "from"), (211, "grid")), ((0, "vom"), (194, "Netz"))),
    "today": (((0, "today"),), ((0, "heute"),)),
    "expected": (((0, "expected"),), ((0, "erwartet"),)),
    "tomorrow": (((0, "tomorrow"),), ((0, "morgen"),)),
    "lasts": (((0, "until"),), ((0, "bis"),)),
    "now": (((0, "charge"), (290, "now")), ((0, "jetzt"), (198, "laden"))),
    "shine": (((0, "with"), (184, "the"), (332, "sun")), ((0, "mit"), (142, "Sonne"))),
    "full": (((0, "full"), (149, "at")), ((0, "voll"), (167, "um"))),
    "inside": (((0, "now"),), ((0, "jetzt"),)),
    "off": (((0, "turn"), (187, "off")), ((0, "aus"), (133, "schalten"))),
    "on": (((0, "turn"), (187, "on")), ((0, "ein"), (113, "schalten"))),
    "living": (((0, "Living"), (242, "room")), ((0, "Wohn"), (229, "zimmer"))),
    "kitchen": (((0, "Kitchen"),), ((0, "Küche"),)),
    "upper": (((0, "Bedroom"),), ((0, "Schlaf"), (240, "zimmer"))),
    "window": (((0, "window"), (320, "open")), ((0, "Fenster"), (315, "offen"))),
    "rain": (((0, "rain"), (170, "at")), ((0, "Regen"), (258, "um"))),
    "locked": (((0, "locked"),), ((0, "zu"),)),
    "open": (((0, "open"),), ((0, "offen"),)),
    "hold": (((0, "hold"), (188, "to"), (293, "open")), ((0, "halten"), (262, "öffnet"))),
    "lock": (((0, "lock"),), ((0, "zu"), (91, "machen"))),
}
STARS = ((8.2, 3.1), (63.0, 7.6), (74.4, 23.4), (96.2, 14.9), (3.9, 19.6), (91.0, 2.6), (45.7, 9.5), (81.6, 13.2), (57.3, 2.2), (87.4, 28.1),
         (1.9, 6.0), (69.6, 15.8), (99.0, 26.2), (15.1, 1.4), (54.0, 16.9), (78.8, 4.9), (27.3, 5.4), (33.6, 14.1), (12.9, 25.3), (93.6, 20.9),
         (66.1, 28.8), (38.8, 2.9), (22.4, 19.2), (84.5, 8.3), (60.2, 22.7), (6.4, 30.4), (72.0, 1.1))


class Glass:
    """One panel's composition: how many pixels a metre is, where the house stands, where the figures go."""

    MARGIN = 60, 110        # how far the world reaches past the glass on each side: it glides to make room for what was touched

    def __init__(self, width, height, metre, house, horizon, cap, hour, power, flips, language="en"):
        self.screen, self.language = (width, height), language
        self.width, self.height = width + 2 * self.MARGIN[0], height + 2 * self.MARGIN[1]
        self.horizon = horizon
        self.house = tuple((share * size + 100 * margin) / whole for share, size, margin, whole in zip(house, self.screen, self.MARGIN, (self.width, self.height)))
        width, height = self.width, self.height
        self.cap, self.hour, self.power, self.flips = cap, hour, power, flips
        if self.screen[0] > 600:
            self.large, self.small, self.box, self.second, self.power_word = 46, 20, (600, 112), (205, 52), (205, 92)
            self.choices = (205, 52), (412, 52)
            self.path = 41, 94, 15, 36        # the suns' way: from, to, its top, its foot
        else:
            self.large, self.small, self.box, self.second, self.power_word = 40, 18, (420, 160), (175, 46), (175, 82)
            self.choices = (175, 20), (175, 68)
            self.path = 9, 93, 29, 43
        self.across, self.down = metre * 100 / width, metre * 100 / height
        self.tilt, self.upright = math.sin(math.radians(PITCH)), math.cos(math.radians(PITCH))
        self.full = {"width": "100%", "height": "100%", "at": [50, 50]}

    def camera(self, names=(), **more):
        toward = -math.cos(math.radians(PHI)) * .002, math.sin(math.radians(PHI)) * .002      # so flat that `ramps`, not the light, places a level
        levels_at = {}
        for name in names:
            _, line, up = RAMPS[name]
            if line in ROOMS:
                levels_at[name] = [f"{{{number(up + index * .3)}-pow(1-{line},1.5)*dark*0.3}}" for index in range(7)]
            elif line == "pane":        # a pane no lamp stands behind
                levels_at[name] = [f"{{{number(index * .3)}-dark*0.3}}" for index in range(7)]
            elif line in COURSES:
                levels_at[name] = [f"{{{number(up + hour / 10)}-{'north' if line == 'north' else 'hour'}*0.1}}" for hour in levels(COURSES[line])]
            else:
                levels_at[name] = [f"{{{number(up + index * .3)}-{line}*0.3}}" for index in range(7)]
        return {"angle": f"{{{TURN}}}", "pitch": PITCH, "scale": [round(self.across, 4), round(self.down, 4)], "at": list(self.house),
                "light": [round(toward[0], 5), round(toward[1], 5), 1], "levels": [0], **({"ramps": levels_at} if levels_at else {}), **more}

    def group(self, name, children, binding=None, **more):
        return {"type": "shapes", "id": name, **self.full, **({"binding": binding} if binding else {}), **more, "children": children}

    def place(self, x, y, z=0.0):
        """Where a point of the garden lands, for what is drawn flat."""
        return [f"{{{number(self.house[0])}+{number(self.across)}*({number(x)}*c+{number(y)}*s)}}",
                f"{{{number(self.house[1])}+{number(self.down * self.tilt)}*({number(y)}*c-{number(x)}*s)-{number(self.down * self.upright * z)}}}"]

    def air(self):
        """Air and ground for each step of the day, one pair showing: a `shapes` box has no dithered ramp, and a node's class picked by number waits for the lift.
        They stand by the dozen in a box that hides them all, so a turn asks a dozen dozens and the pairs of one; a whole dozen is one `dozen` instance."""
        dozens = []
        for index, (begins, (zenith, middle, horizon, far, near)) in enumerate(STEPS):
            ends = STEPS[index + 1][0] if index + 1 < len(STEPS) else SKY[-1][0]
            if index % DOZEN == 0:
                dozens.append({"hidden": [begins, ends], "pairs": []})
            dozens[-1]["hidden"][1] = ends
            out = f"{HOUR}>={number(ends)}&&{HOUR}<{number(SKY[-1][0])}" if index == 0 else f"abs({HOUR}-{(begins + ends) / 2:.3f})>{(ends - begins) / 2 + .001:.3f}"
            dozens[-1]["pairs"].append((f"{{{out}}}", round((begins + ends) / 2, 3), round((ends - begins) / 2 + .001, 3), zenith, middle, horizon, far, near))
        nodes = []
        for index, dozen in enumerate(dozens):
            begins, ends = dozen["hidden"]
            hidden = f"{{{HOUR}>={number(ends)}&&{HOUR}<{number(SKY[-1][0])}}}" if index == 0 else f"{{{HOUR}<{number(begins)}||{HOUR}>={number(ends)}}}"
            if index and len(dozen["pairs"]) == DOZEN:
                nodes.append({"type": "dozen", "id": f"d{index}", "hidden": hidden,
                              **{f"{part}{slot}": value for slot, pair in enumerate(dozen["pairs"]) for part, value in zip(PAIR, pair[1:])}})
            else:      # the first dozen, whose first step is the night after 21.8 too, and the day's last steps, fewer than a dozen
                nodes.append({"type": "box", **self.full, "hidden": hidden, "children": [self.pair(out, *colours) for out, _, _, *colours in dozen["pairs"]]})
        return nodes

    def pair(self, out, zenith, middle, horizon, far, near):
        """One step's air over its ground; each argument a value or a `dozen` param."""
        return {"type": "box", **self.full, "hidden": out, "children": [
            {"type": "box", "class": "sky", "at": [50, self.horizon / 2], "style": {"background-color": zenith, "gradient-via": middle, "gradient-to": horizon}},
            {"type": "box", "class": "ground", "at": [50, 50 + self.horizon / 2], "style": {"background-color": horizon, "gradient-via": far, "gradient-to": near}}]}

    def dozen(self):
        """The `dozen` component: twelve pairs, each its five colours and the centre and half of its hours, as params.
        A pair works out when it hides from those two numbers, so the text pool holds one expression a place in the dozen, not one a step."""
        hour = re.sub(r"\b([a-z_]+)\b(?!\()", r"/\1", HOUR)      # a component reads a document key as /key
        return {"params": {f"{part}{slot}": None for slot in range(DOZEN) for part in PAIR},
                "root": {"type": "box", **self.full, "children": [
                    self.pair(f"{{abs({hour}-centre{slot})>half{slot}}}", *({"param": f"{part}{slot}"} for part in PAIR[2:])) for slot in range(DOZEN)]}}

    def ring(self):
        """The dial. It stops where the house always stands before it."""
        def point(degrees):
            return [round(RING * math.cos(math.radians(degrees)), 3), round(RING * math.sin(math.radians(degrees)), 3), 0]
        arcs = [{"type": "polyline", "class": f"{{'r{{{SHADE_STEP}}}'}}", "points": [point(-80 + 42.5 * arc + 85 / 16 * i) for i in range(9)]} for arc in range(8)]
        return self.group("ring", arcs, SHADE_BINDING, camera={**self.camera(), "angle": 0, "light": [0, 0, 1]})

    def now_stone(self):
        """The one mark on the dial, and what a finger is asked to take: a pebble with a thickness, larger while it is held.
        Untouched, a ring runs out from it and it goes a little ahead and back, every 6 s."""
        wide, high = .0125 * self.across * self.width, .0125 * self.down * self.tilt * self.height       # 1.25 m on the ground, in pixels
        side = .3 * self.down * self.upright * self.height / 100
        held, x = "(1+0.3*turning)", f"{number(self.house[0])}+{number(self.across * RING)}*cos({PHI}+15*(look-ahead))"
        y = f"{number(self.house[1])}-{number(self.down * self.tilt * RING)}*sin({PHI}+15*(look-ahead))"

        def disc(color, share, up, down):
            """A round of `share` of the pebble, from `down` to `up` pixels over the ground, its side straight."""
            tall = high * share + up - down
            half, turn = 50 * high * share / tall, [math.radians(12 * i) for i in range(16)]
            above = [f"{50 - 50 * math.cos(at):.1f} {half - half * math.sin(at):.1f}" for at in turn]
            below = [f"{50 + 50 * math.cos(at):.1f} {100 - half + half * math.sin(at):.1f}" for at in turn]
            outline = "M" + "L".join(above + below) + "Z"
            return {"type": "path", "style": {"fill-color": color}, "d": outline, "rotate": 0, "width": f"{{{number(wide * share)}*{held}}}", "height": f"{{{number(tall)}*{held}}}",
                    "at": [f"{{{x}}}", f"{{{y}-{number((up + down) / 2 * 100 / self.height)}*{held}}}"]}
        return self.group("dial", [disc("#B9472F", 1, side, 0), disc("#FFF4DE", 1, side, side)],
                          {"ahead": "{look==0&&!turning?1.6*pow(sin(180*clamp(wrap(g.uptime/6000,1)*4-3,0,1)),2):0}"})

    def tree(self, before):
        (x, y), side = TREE_AT, f"({number(TREE_AT[1])}*c-{number(TREE_AT[0])}*s)"
        foot, unit = self.place(x, y), TREE_HEIGHT / 100            # a hundredth of its height, in metres
        parts = []
        for name, (left, top, wide, high), outline in TREE:
            aside, up = (left + wide / 2 - 36) * unit * self.across, (100 - top - high / 2) * unit * self.down * self.upright
            parts.append({"type": "path", "class": f"{{'{name}{{{LEAF}}}'}}", "d": outline, "view": [left, top, wide, high],
                          "rotate": 0,           # a path that only `at` moves repaints its edges and leaves its inside behind; a turned one repaints whole
                          "width": percent(wide * unit * self.across), "height": percent(high * unit * self.down * self.upright),
                          "hidden": f"{{{side}{'<=' if before else '>'}0}}", "at": [foot[0][:-1] + f"+{number(aside)}}}", foot[1][:-1] + f"-{number(up)}}}"]})
        return self.group("tree_before" if before else "tree_behind", parts, {**LEAF_BINDING, **FACING})

    def tree_shadow(self, reach):
        """The crown's own outline laid on the ground, from the trunk's foot along the light."""
        aside = self.across * math.sin(math.radians(PHI)), self.down * self.tilt * math.cos(math.radians(PHI))
        ahead = self.across * math.cos(math.radians(PHI)), -self.down * self.tilt * math.sin(math.radians(PHI))
        points = [[f"{{foot{'xy'[axis]}+{number(TREE_HEIGHT * out * aside[axis])}+{number(TREE_HEIGHT * up * ahead[axis])}*reach}}" for axis in (0, 1)] for out, up in TREE_SHADE]
        foot = {f"foot{axis}": place.replace("*c", "*" + FACING["c"][1:-1]).replace("*s)", "*" + FACING["s"][1:-1] + ")") for axis, place in zip("xy", self.place(*TREE_AT))}
        return self.group("tree_shadow", [{"type": "polygon", "class": SHADOW, "points": points}], {**SHADE_BINDING, "reach": reach, **foot})

    def smoke(self):
        points, half = 21, 10
        up = f"(min(i,{points - 1}-i)/{half})"            # 0 at the chimney, 1 above the glass, and down the other side
        top = self.house[1] - self.down * self.upright * FLUE
        sway = 800 / self.width * 1.25
        x = f"{number(self.house[0])}+{up}*rises*{number(7 * sway)}+{up}*rises*1.5*sin(300*{up}-g.uptime*0.09)+(i<{points / 2}?1:0-1)*{number(sway)}*rises*(0.12+1.1*{up}*(1-{up}*{up}))"
        return self.group("smoke", [{"type": "polygon", "class": SMOKE, "hidden": "{rises<0.02}",
                                     "points": [[f"{{{x}}}", f"{{{number(top)}-{up}*rises*{number(top - 100 * (self.MARGIN[1] - 80) / self.height)}}}"] for _ in range(points)]}, *self.asking()],
                          {"tone": turns(*self.flips[0]), "gone": {"expr": "linked?0:1", "ease": {"duration": 600, "timing-function": "ease-out"}},
                           "rises": {"expr": "heating&&linked?1:0", "ease": {"duration": 1800, "timing-function": "ease-in-out"}}})

    def asking(self):
        """The house does not answer: instead of smoke, three dots over the chimney, one after another, as a screen shows that it waits."""
        size, top = .30 * self.across * self.width / 100, self.house[1] - self.down * self.upright * (FLUE + .75)
        dots = []
        for index in range(3):
            beat = f"max(0,sin(g.uptime*0.2-{60 * index}))"
            across = f"{{gone*{number(size * (1.2 + .5 * index))}*(1+0.35*{beat})}}"
            dots.append({"type": "box", "class": SMOKE, "hidden": "{gone<0.02}", "width": across, "height": across,
                         "at": [number(self.house[0] + self.across * .31 * index * index), f"{{{number(top - self.down * .95 * index)}-{number(self.down * .25)}*{beat}}}"]})
            dots[-1]["at"][0] = float(dots[-1]["at"][0])
        return dots

    # -- what is written: every node of a sign is placed in pixels of the sign's own box
    def sign(self, name, corner, size, children, binding, **more):
        """A group of writing, its box in pixels of the glass; `corner` may be a pair of expressions for where its left top is."""
        width, height = self.screen
        across, down = (f"{{{number(50 * size[axis] / whole)}+({place})*{number(100 / whole)}}}" if isinstance(place, str) else (place + size[axis] / 2) * 100 / whole
                        for axis, (place, whole) in enumerate(zip(corner, (width, height))))
        if "ease" in more:
            across, down = ({"expr": side[1:-1], "ease": more["ease"]} for side in (across, down))
            del more["ease"]
        return {"type": "shapes", "id": name, "width": percent(size[0] * 100 / width), "height": percent(size[1] * 100 / height), "at": [across, down], "binding": binding, **more,
                "children": [node(size) for node in children]}

    @staticmethod
    def outline(size, view, d, x, base, scale, above=0, **more):
        """An outline whose left end is `x` (a number or an expression, in pixels) and whose baseline is `base`; `view` its own box, capitals ending at `above`."""
        wide, tall = view[2] * scale, view[3] * scale
        across = f"{{({x})*{round(100 / size[0], 3)}+{round(wide * 50 / size[0], 2)}}}" if isinstance(x, str) else (x + wide / 2) * 100 / size[0]
        return {"type": "path", "class": FIGURE, "view": view, "width": percent(wide * 100 / size[0]), "height": percent(tall * 100 / size[1]),
                "at": [across, (base + (view[1] + view[3] - above) * scale - tall / 2) * 100 / size[1]], "d": d, **more}

    def word(self, name, x, base, cap, hidden=None):
        """A phrase in the panel's language, a node a word."""
        made = []
        for place, one in PHRASES[name][self.language == "de"]:
            width, d = WORDS[one]
            start = f"{x}+{number(place * cap / 60)}" if isinstance(x, str) else x + place * cap / 60
            made.append(lambda size, width=width, d=d, start=start: self.outline(size, [0, -4, width, 88], d, start, base, cap / 60, 60, **({"hidden": f"{{{hidden}}}"} if hidden else {})))
        return made

    def width_of(self, name):
        """How wide a phrase is, a capital being 60 high."""
        place, one = PHRASES[name][self.language == "de"][-1]
        return place + WORDS[one][0]

    def mark(self, sign, x, base, cap, hidden=None):
        view = [0, 0, WIDTHS[sign], FIGURE_HEIGHT]
        if sign == "." and self.language == "de":        # a comma
            comma = "M0 123L19 123L19 128L10 145L2 145L8 123L0 123L0 104L19 104L19 123Z"
            return lambda size: self.outline(size, [0, 0, 19, 146], comma, x, base, cap / CAP, 123, **({"hidden": f"{{{hidden}}}"} if hidden else {}))
        return lambda size: self.outline(size, view, FIGURES[sign], x, base, cap / CAP, 123, **({"hidden": f"{{{hidden}}}"} if hidden else {}))

    def digit(self, value, x, base, cap, signs, unless=""):
        """One place, a node a figure: dearer to hold than `number`, and a third of the work when it changes."""
        return [lambda size, sign=sign: self.outline(size, [0, 0, CELL, FIGURE_HEIGHT], FIGURES[sign], x, base, cap / CAP, 123, hidden=f"{{{unless}{value}!={sign}}}") for sign in signs]

    def number(self, value, x, base, cap, cells, least, mark=None, whole="0", gone="0"):
        """`value`, a whole number, in `cells` places of which at least `least` show; `mark` stands before the last one (.) or two (:).
        One set of ten figures, repeated for the places. `whole`: the last place is not shown."""
        scale, places = cap / CAP, cells - 1
        cell, behind = CELL * scale, {".": 1, ":": 2, None: 0}[mark]
        room = {".": WIDTHS["."] + 17.9, ":": WIDTHS[":"] + 28, None: 0}[mark] * scale
        lead = "".join(f"-({value}<{10 ** power})" for power in range(least, cells))
        start = f"{x}+{number(cell)}*(0{lead})" if lead else str(x)

        def row(size):
            place = f"{start}+{number(cell)}*i" + (f"+{number(room)}*(i>{places - behind})" if mark else "")
            power = f"pow(10,{places}-i)"
            shown = "".join(f"{one}||" for one in (gone if gone != "0" else "", f"i=={places}&&{whole}" if whole != "0" else "") if one)
            zeros = f"i<{cells - least}&&{value}<{power}||" if lead else ""        # a leading nought is the only figure the places before the first one can show
            glyphs = [self.outline(size, [0, 0, CELL, FIGURE_HEIGHT], FIGURES[sign], place, base, scale, 123, hidden=f"{{{shown}{'' if int(sign) else zeros}floor({value}/{power})%10!={sign}}}") for sign in "0123456789"]
            return {"type": "repeat", "count": cells, "children": glyphs}
        made = [row]
        if mark:
            made.append(self.mark(mark, f"{start}+{number((cells - behind) * cell + {'.': 8.95, ':': 26}[mark] * scale)}", base, cap, "||".join(one for one in (f"{value}<0", gone, whole) if one != "0")))
        return made, f"{start}+{number(cells * cell + room)}-{whole}*{number(cell + room)}"

    def clock(self):
        (x, base), scale = self.hour, self.cap / CAP
        up = self.cap + 34
        cell, behind = CELL * scale, (WIDTHS[":"] + 28) * scale
        shown = self.digit("floor(hours/10)", 0, up, self.cap, "012") + self.digit("hours%10", cell, up, self.cap, "0123456789") + [self.mark(":", 2 * cell + 14 * scale, up, self.cap)]
        shown += self.digit("floor(minutes/10)", 2 * cell + behind, up, self.cap, "012345") + self.digit("minutes%10", 3 * cell + behind, up, self.cap, "0123456789")
        wide = (4 * CELL + WIDTHS[":"] + 22.4) * scale
        later = f"now+{AHEAD}"
        for name, when in (("expected", f"{AHEAD}<0.05||{later}>=24"), ("tomorrow", f"{later}<24")):
            shown += self.word(name, wide - self.width_of(name) * .275 - 2, 18, 16.5, when)
        # away from now the minutes go in fives
        return self.sign("clock", (x, base - up), (math.ceil(wide) + 2, up + 6), shown, {
            "tone": turns(*self.flips[1]), "hours": f"{{floor({HOUR}+0.0084)%24}}", "minutes": f"{{floor(wrap({HOUR}+0.0084,1)*60/({AHEAD}==0?1:5))*({AHEAD}==0?1:5)}}"})

    def balance(self):
        """What the sun leaves over or the grid adds, in kW, and a word that says which; nothing while the house does not answer."""
        (x, base), scale = self.power, self.cap / CAP
        tenths, small = f"round(10*abs({SUN}-{USE}))", self.cap * .62
        shown, end = self.number(tenths, 0, 40, self.cap, 3, 2, ".")
        shown += [self.mark("k", f"{end}+{number(19.8 * scale)}", 40, small), self.mark("W", f"{end}+{number(19.8 * scale + (WIDTHS['k'] + 7.83) * scale * .62)}", 40, small)]
        shown += self.word("spare", 1, 71, small, f"{SUN}<{USE}") + self.word("grid", 1, 71, small, f"{SUN}>={USE}")
        return self.sliding("balance", (x, base - 40), (190, 84), shown, {**ENERGY, "tone": turns(*self.flips[0])}, "f==0", True)

    # what was touched: its place, how far the world glides for it (pixels), the box a finger may hit (mm), from which side it is seen
    THINGS = {
        1: ("roof", (-1.2, 1.79, 5.0), 46, (30, 16), f"cos({TURN})<-0.25"),
        2: ("battery", (2.1, 3.3, .3), -92, (18, 10), f"cos({TURN})<0.1"),
        3: ("car", (6.4, 4.35, .7), -92, (22, 15), None),
        4: ("chimney", (0, 0, 6.9), 52, (14, 18), None),
        5: ("living", (-3.85, 2.95, 1.2), -92, (24, 15), f"cos({TURN})<0.1"),
        6: ("kitchen", (2.1, 2.95, 1.75), -92, (18, 14), f"cos({TURN})<0.1"),
        7: ("bedroom", (4.2, 0, 3.7), 24, (14, 14), f"sin({TURN})>-0.1"),
        8: ("door", (-.57, 2.95, 1.2), -92, (12, 15), f"cos({TURN})<0.1"),
        9: ("living_west", (-6.6, 0, 1.3), -92, (24, 15), f"sin({TURN})<0.1"),
        10: ("bedroom_west", (-6.6, 0, 3.8), 24, (15, 14), f"sin({TURN})<0.1"),
        11: ("wing", (6, 1.35, 1.2), -92, (17, 14), f"cos({TURN})<0.1"),
    }
    SAME = {9: 5, 10: 7, 11: 6}
    GLIDE = {"duration": 620, "timing-function": "ease-in-out"}

    def moving(self, name, children):
        """A box as large as the world, which glides by what `f`, the thing touched, asks for."""
        near = 1 if self.screen[0] > 600 else .55        # on the small glass the hour stands under the house
        down = "+".join(f"{round(shift * near) if shift > 0 else shift}*(f=={thing})" for thing, (_, _, shift, _, _) in self.THINGS.items() if thing not in self.SAME)
        aside = round(-26 * near * 100 / self.screen[0], 2)        # and a little to the left, off the hour
        return {**self.world(children), "id": name, "at": [{"expr": f"50{aside}*(f==1||f==4||f==7)", "ease": self.GLIDE}, {"expr": f"50+({down})*{number(100 / self.screen[1])}", "ease": self.GLIDE}]}

    def yard(self, before):
        out = f"cos({TURN}){'<' if before else '>='}0"
        return self.group("yard" if before else "yard_behind", ([battery(), *leaf()] if before else []) + car(), {**CLOCK, "load": LOAD, "level": LEVEL, "dark": DARK}, hidden=f"{{{out}}}", camera=self.camera(YARD))

    def flow(self):
        """Light that runs along the ground: between the grid at the garden's edge and the house, and to the car while it charges."""
        spare = f"({SUN}-{USE})"
        dot = {"type": "box", "class": "stroke", "width": 9, "height": 5}
        run = [{**dot, "position": [.2, f"{{3.7+4.6*wrap(sign({spare})*{PACE}/2600+{index / 4:g},1)}}", 0], "hidden": f"{{!south||abs{spare}<0.1}}"} for index in range(4)]
        x0, x1, y0, y1 = CAR

        def out(edge, way, cut=0):        # from under the car to a good way round it, in twenty minutes
            return f"{{{number(edge - way * (.6 - cut * .3))}{'+' if way > 0 else '-'}{number(1.02 - cut * .3)}*warm}}"
        corners = [(out(x0, -1), out(y0, -1, 1)), (out(x0, -1, 1), out(y0, -1)), (out(x1, 1, 1), out(y0, -1)), (out(x1, 1), out(y0, -1, 1)),
                   (out(x1, 1), out(y1, 1, 1)), (out(x1, 1, 1), out(y1, 1)), (out(x0, -1, 1), out(y1, 1)), (out(x0, -1), out(y1, 1, 1))]
        run += [{"type": "face", "class": "charging", "hidden": "{warm<=0}", "points": [[x, y, 0] for x, y in corners[::way]]} for way in (1, -1)]        # it stands in light while it charges
        return self.group("flow", run, {**ENERGY, "south": f"{{linked&&cos({TURN})>0.05}}", "warm": f"{{(car_rate>0)*clamp(3*min(now+{AHEAD}-car_from,car_full-now-look-far*go)+3*({AHEAD}==0&&now>=car_from),0,1)}}"}, camera=self.camera())

    def rain(self):
        """It rains when it is said to."""
        width, height = self.screen
        fall = f"wrap({PACE}/620+k*0.618,1)"
        x = f"wrap(k*37,100)-3*{fall}"
        return {"type": "shapes", "id": "rain", "width": "100%", "height": "100%", "at": [50, 50], "hidden": f"{{abs(now+{AHEAD}-rain_at-0.75)>0.75}}", "children": [
            {"type": "repeat", "count": 22, "as": "k", "children": [{"type": "line", "class": "drop", "points": [[f"{{{x}}}", f"{{116*{fall}-10}}"], [f"{{{x}-0.6}}", f"{{116*{fall}-4}}"]]}]}]}

    def suns(self):
        """The sun's way over the sky, a disc an hour, as large as what it gives; what is still to come is pale. Shown while the roof is asked."""
        left, right, top, foot = self.path
        discs, size = [], (self.path[1] - self.path[0]) * self.screen[0] / 1000 * .92
        for hour in range(8, 19):
            low = hour - hour % 2
            power = f"s{hour}" if hour == low else f"(s{low}+s{low + 2})/2"
            share, way = (hour - 8) / 10, math.sin(math.pi * (hour - 6.6) / 12.8)
            wide = f"{{max(rise,0)*{number(size / 2.236)}*sqrt({power})*(1+0.35*max(0,1-abs(hour-{hour})))}}"
            for name, away in (("sun_was", f"till<{hour}"), ("sun_comes", f"till>={hour}")):
                discs.append({"type": "box", "class": name, "width": wide, "height": wide, "hidden": f"{{rise<0.02||{away}}}",
                              "at": [round(left + (right - left) * share, 2), round(foot - (foot - top) * way, 2)]})
        return {"type": "shapes", "id": "suns", "width": "100%", "height": "100%", "at": [50, 50], "hidden": "{f!=1&&look!=0}",
                "binding": {"hour": f"{{f==1?{HOUR}:0}}", "till": f"{{now+{AHEAD}<24?now:0}}", "rise": {"expr": "f==1&&linked?1:0", "ease": {"duration": 700, "timing-function": "overshoot"}}}, "children": discs}

    def touch(self):
        """One place to touch a thing, on the thing; a press that moves is the turn's."""
        dots = self.screen[0] / (152.4 if self.screen[0] > 600 else 71.8)
        spots = []
        for thing, (name, at, _, (wide, high), away) in self.THINGS.items():
            shown = self.SAME.get(thing, thing)
            far, way = math.hypot(at[0], at[1]), math.degrees(math.atan2(at[1], at[0])) + 270 - PHI        # one turn each: the place in the garden as a distance and a way
            around = f"15*(now+{AHEAD}){number(-way) if way > 0 else '+' + number(-way)}"
            x = f"{{{number(self.house[0])}+{number(self.across * far)}*cos({around})}}"
            y = f"{{{number(self.house[1] - self.down * self.upright * at[2])}-{number(self.down * self.tilt * far)}*sin({around})}}"
            act = {"set": {"f": shown, "above" if shown in (1, 4, 7) else "below": shown}, "emit": f"house.{name.split('_')[0]}"}
            if shown in (5, 6, 7):
                room = {5: "living", 6: "kitchen", 7: "upper"}[shown]
                act["set"][f"{room}_on"] = f"{{!{room}_on}}"
            spots.append({"type": "box", "id": f"touch_{name}", "width": round(wide * dots), "height": round(high * dots), "at": [x, y], "class": "spot", "on": {"tap": act}, **({"hidden": f"{{{away}}}"} if away else {})})
        box = self.moving("touch", spots)
        return {**box, "hidden": "{!linked}", "while": [{"state": "pressed", "background-opacity": 0}], "on": {"tap": {"set": {"f": 0}}}}        # a touch beside the things closes what is open; the stone on the dial grows under every press, so nothing is painted here

    def sliding(self, name, corner, size, children, binding, when, up):
        """A sign that glides in as the house makes room. A node's centre stays on the glass, so the box is twice as tall as its writing, which stands
        in the half that is past the edge when the centre is on it: over the top (`up`) or under the bottom."""
        width, height = self.screen
        made = self.sign(name, corner, size, children, binding)

        def halve(node):
            if "children" in node:
                return {**node, "children": [halve(one) for one in node["children"]]}
            tall, (x, y), low = node["height"], node["at"], 0 if up else 50
            y = {**y, "expr": f"({y['expr']})/2+{low}"} if isinstance(y, dict) else y / 2 + low
            return {**node, "height": percent(float(tall[:-1]) / 2) if isinstance(tall, str) else tall, "at": [x, y]}
        made["children"] = [halve(node) for node in made["children"]]
        made["height"] = percent(size[1] * 200 / height)
        shown = corner[1] + size[1] if up else corner[1]
        made["at"] = [made["at"][0], {"expr": f"linked&&({when})?{number(shown * 100 / height)}:{0 if up else 100}", "ease": self.GLIDE}]
        return made

    def unit(self, sign, end, line, high, small, hidden):
        """What a figure counts, right behind it."""
        after = f"{end}+{number(high * .25)}"
        if sign == "kW":
            return [self.mark("k", after, line, high, hidden), self.mark("W", f"{after}+{number((WIDTHS['k'] + 7.83) * high / CAP)}", line, high, hidden)]
        view, above, up = {"%": ([0, -4, 94, 106], 100, 0), "°": ([0, -4, 43, 46], 40, high)}[sign]
        return [lambda size: self.outline(size, view, UNITS[sign], after, line - up, (high if sign == "%" else small) / 100, above, hidden=f"{{{hidden}}}")]

    def above(self):
        """What the roof, the chimney and the window under the gable say, in the sky over them. `above` is the last of them that was touched."""
        cap, small, line, below = self.large, self.small, self.large + 6, self.large + 6 + self.small * 2
        value = f"round(10*(above==1?{SUN[1:-1]}:above==4?target:upper_t))"
        shown, end = self.number(value, f"(above==4?{cap}:0)", line, cap, 3, 2, ".", gone="above==0")
        shown += self.unit("kW", end, line, cap * .6, cap, "above!=1") + self.unit("°", end, line, cap * .6, cap, "above<4")
        part, over = self.number("round(10*part)", f"(above==4?{number(self.width_of('inside') * small / 60 + small * .5)}:0)", below, small, 3, 2, ".", gone="above!=1&&above!=4")
        shown += part + self.unit("kW", over, below, small, small, "above!=1")
        shown.append(lambda size: self.outline(size, [-1, -4, 77, 106], UNITS["h"], f"{over}+{number(small * .25 + (WIDTHS['k'] + WIDTHS['W'] + 20.6) * small / CAP)}", below, small / 100, 100, hidden="{above!=1}"))
        shown += self.word("today", f"{over}+{number(small * 3.5)}", below, small, f"above!=1||now+{AHEAD}>=24") + self.word("tomorrow", f"{over}+{number(small * 3.5)}", below, small, f"above!=1||now+{AHEAD}<24")
        shown += self.word("inside", 1, below, small, "above!=4") + self.word("upper", 1, below, small, "above!=7")
        shown += self.word("off", *self.power_word, small, "above!=4||!heating") + self.word("on", *self.power_word, small, "above!=4||heating")
        shown += [lambda size: self.outline(size, [0, 59, 56, 11], "M0 70L56 70L56 59L0 59Z", 0, line - cap * .3, cap / 100, 70, hidden="{above!=4}"),
                  lambda size: self.outline(size, [0, 30, 69, 69], "M29 99L40 99L40 70L69 70L69 59L40 59L40 30L29 30L29 59L0 59L0 70L29 70Z", f"{end}+{number(cap * .75)}", line, cap / 100, 100, hidden="{above!=4}")]
        top = self.power[1] - 40
        return self.sliding("above", (self.power[0], top), (440, 112), shown, {
            **SUNNY, "tone": turns(*self.flips[0]), "part": f"{{above==4?inside:now+{AHEAD}>=24?sun_tomorrow:sun_today}}"}, "f==1||f==4||f==7", True)

    def below(self):
        """What the battery, the car, the two rooms and the door say, on the ground before them: a figure, a line under it, and to the right what can be
        done. `below` is the last of them that was touched."""
        cap, small, size, second = self.large, self.small, self.box, self.second
        line, under = cap + 6, cap + 6 + small * 2
        shown, end = self.number("round(10*(below==2?level:below==3?load:below==5?living_t:kitchen_t))", 0, line, cap, 3, 2, ".", whole="(below<4)", gone="below==0||below==8")
        shown += self.unit("%", end, line, cap * .6, cap, "below!=2&&below!=3") + self.unit("°", end, line, cap * .6, cap, "below!=5&&below!=6")
        full, until, rain = (number(place + self.width_of(name) * small / 60 + small * .5) for name, place in (("full", 0), ("lasts", 0), ("rain", second[0])))
        hours, _ = self.number("hhmm", f"(below==6?{rain}:below==3||bank_fills?{full}:{until})", under, small, 4, 4, ":")
        shown += hours + self.word("lasts", 1, under, small, "below!=2||bank_fills") + self.word("full", 1, under, small, "hhmm<0||below==6||below==2&&!bank_fills")
        shown += self.word("living", 1, under, small, "below!=5") + self.word("kitchen", 1, under, small, "below!=6")
        shown += self.word("locked", 1, line, cap * .72, "below!=8||!locked") + self.word("open", 1, line, cap * .72, "below!=8||locked")
        first, other = self.choices
        shown += self.word("now", *first, small * 1.1, "below!=3") + self.word("shine", *other, small * 1.1, "below!=3")
        shown += self.word("window", *second, small, "below!=6||!kitchen_w") + self.word("rain", second[0], under, small, "below!=6||!kitchen_w")
        shown += self.word("hold", *second, small, "below!=8||!locked") + self.word("lock", *second, small, "below!=8||locked")
        # a stroke of gold under what is chosen
        spans, glide = [self.width_of(name) * small * 1.1 / 60 for name in ("now", "shine")], {"duration": 420, "timing-function": "ease-in-out"}
        def either(which):        # noqa: E306
            return {"expr": f"car_mode==2||go>0?{number(which(other, spans[1]))}:{number(which(first, spans[0]))}", "ease": glide}
        shown.append(lambda box: {"type": "box", "class": "stroke", "hidden": "{below!=3||car_mode==0&&go<=0}", "height": 5, "width": f"{{car_mode==2||go>0?{number(spans[1])}:{number(spans[0])}}}",
                                  "at": [either(lambda at, span: (at[0] + span / 2) * 100 / size[0]), either(lambda at, span: (at[1] + small * .62) * 100 / size[1])]})
        when = "(below==3?car_full:below==2?bank_until:rain_at)"
        return self.sliding("below", (self.power[0], self.screen[1] - size[1] - 4), size, shown, {
            "tone": turns(*self.flips[2]), "load": LOAD, "level": LEVEL,
            "hhmm": f"{{below==6&&kitchen_w||below==3&&car_rate>0||below==2?floor({when}%24)*100+floor({when}%1*60+0.01):-1}}"}, "f==2||f==3||f==5||f==6||f==8", False)

    def actions(self):
        """The places a finger takes in the layer, over its words."""
        left, top, low = self.power[0], self.power[1] - 40, self.screen[1] - self.box[1] - 4
        made, small = [], self.small * 1.1

        def spot(name, shown, x, y, wide, high, **more):
            made.append({"type": "box", "id": name, "class": "spot", "width": round(wide), "height": round(high), "at": [(x + wide / 2) * 100 / self.screen[0], (y + high / 2) * 100 / self.screen[1]],
                         "hidden": f"{{f!={shown}}}", **more})
        reach = 48 if self.screen[0] > 600 else 60        # nine millimetres
        (x, y), wide = self.choices[0], self.width_of("now") * small / 60
        spot("charge_now", 3, left + x - 12, low + y - small / 2 - reach / 2, wide + 24, reach, on={"tap": {"set": {"car_mode": 1, "car_from": "{now}", "car_rate": 16, "car_full": "{now+(car_goal-car)/16}"}, "emit": "car.charge_now"}})
        # "With the sun" is a drag that lets go at once: the only thing a panel moves by itself in a 3D scene is a drag's way to its step, so this
        # one carries `go` from 0 to 1, and the day runs on to the hour the car is charged.
        (x, y), wide = self.choices[1], self.width_of("shine") * small / 60
        whole = 4096        # as tall as a box may be, so that all of the word lies just past its middle: the way begins at 0
        made.append({"type": "box", "id": "charge_with_sun", "width": round(wide + 24), "height": whole, "at": [(left + x + wide / 2) * 100 / self.screen[0], (low + y - small / 2 - reach / 2) * 100 / self.screen[1]], "hidden": "{f!=3}",
                     "hit": {"shape": "poly", "points": [[0, 50], [100, 50], [100, round(50 + reach * 100 / whole, 2)], [0, round(50 + reach * 100 / whole, 2)]]},
                     "drag": {"y": {"set": "go", "min": -1, "max": 1, "step": 2, "ease": {"duration": 2000, "timing-function": "ease-in-out"}}}, "on": {"drag-end": {"emit": "car.charge_with_sun"}}})
        cap = self.large
        for name, x, step in (("cooler", -14, -.5), ("warmer", cap * (1.12 + .845 * 2.3) + cap * .6, .5)):
            spot(name, 4, left + x, top - 6, cap * 1.35, cap * 1.35, on={"tap": {"set": {"target": f"{{clamp(target{step:+g},5,30)}}"}, "emit": "heating.target"}})
        x, y = self.power_word
        spot("heating", 4, left + x - 14, top + y - self.small / 2 - reach / 2, max(self.width_of("off"), self.width_of("on")) * self.small / 60 + 28, reach, on={"tap": {"set": {"heating": "{!heating}"}, "emit": "heating.set"}})
        spot("lock", 8, left - 10, low, self.second[0] + self.width_of("hold") * self.small / 60 + 24, self.large + 24, on={"tap": {"set": {"locked": 1}, "emit": "door.lock"}, "hold": {"set": {"locked": 0}, "emit": "door.unlock"}})
        return made

    def back(self):
        """While the day stands at the hour a choice is about, any touch lets it run home; turned from there it runs home too."""
        ease = {"timing-function": "overshoot", "duration": 1800}
        return {"type": "box", "id": "back", "width": "{(go>0.5)*100%}", "height": "100%", "at": [50, 50], "drag": {"zone": {"pad": 0},        # no width, no touch: a disabled box would swallow them all
           
            "x": {"set": "look", "min": -12, "max": 12, "rest": 0, "ease": ease}, "y": {"set": "go", "min": -1, "max": 1, "rest": 0, "travel": "600mm", "ease": ease},
            "mode": "relative", "slop": "0.4mm", "start": "press", "release": "spring"}}

    def world(self, children):
        width, height = self.screen
        return {"type": "box", "id": "world", "width": f"{{{number(self.width * 100 / width)}%}}", "height": f"{{{number(self.height * 100 / height)}%}}", "at": [50, 50], "children": children}

    def screen_doc(self, name):
        reach = f"{{{HOUR}<{FIRST_LIGHT}||{HOUR}>{LAST_LIGHT}?1.5:clamp(sqrt(2.44/pow(max(sin(15*{HOUR}-90),0.02),2)-1),0,6.5)}}"    # the sun's height at an equinox, 50 degrees north
        stars = [{"type": "box", "class": "star", "width": 3 if i % 5 == 0 else 2, "height": 3 if i % 5 == 0 else 2, "at": [x, y * self.horizon / 41]} for i, (x, y) in enumerate(STARS)]
        house = [name for name in RAMPS if not name.startswith("p") and name not in ("dark", "idle", "cs", "cn", "ce", "ct", "glass")]
        return {"lumilang": 1, "id": name, "classes": {**classes(), **{part: {"background-color": SKY[0][1], "gradient-via": SKY[0][1], "gradient-to": SKY[0][1], "width": "100%", "height": percent(high), "gradient-via-at": via, "gradient-direction": "to-bottom", "fill-dither": True} for part, high, via in (("sky", self.horizon, 62), ("ground", 100 - self.horizon, 16))}}, "components": {"dozen": self.dozen()}, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
            *self.air(),
            self.group("stars", stars, hidden=f"{{{HOUR}>4.9&&{HOUR}<20.2}}"),
            self.suns(),
            self.moving("world", [
            self.group("shadow", shadow_casters(), {**SHADE_BINDING, "reach": reach}, camera=self.camera(shadow="{reach*500}")),
            self.tree_shadow(reach), self.ring(), self.now_stone(),
            self.group("window_light", window_light(), {**lamps(("living", "kitchen", "hall")), "low": LOW, "west": f"{{sin({TURN})>-0.2}}", "south": f"{{cos({TURN})>-0.2}}", "north": f"{{cos({TURN})<0.2}}", "dusk": DUSK},
                       camera=self.camera(("poola", "poolb", "poolc"))),
            self.tree(False), self.flow(),
            self.yard(False),
            self.group("house", [main_house(), roof(1), roof(-1), *wing()],
                       {**CLOCK, **lamps(ROOMS), "dark": DARK}, camera=self.camera(house)),
            self.group("roof_top", [panels(), chimney(RIDGE + THICK - .2 * RISE)],
                       {"hope": HOPE, "hour": CLOCK["hour"], **ENERGY}, camera=self.camera(("rs", "idle", "pays", "paysb", "dark"))),
            self.yard(True), self.tree(True), self.smoke()]),
            {"type": "box", "id": "turn", "width": "100%", "height": "100%", "at": [50, 50], "drag": {
                "x": {"set": "look", "min": -12, "max": 12, "rest": 0, "step": .025, "ease": {"timing-function": "overshoot", "duration": 1800}},
                "mode": "relative", "slop": "0.4mm", "pressed": "turning", "release": "spring"}},
            self.rain(), self.touch(), self.clock(), self.balance(), self.above(), self.below(), *self.actions(), self.back()]}}


def tidy(value, key=None):
    """Numbers as short as they draw the same; a sign after a sign written as one."""
    if isinstance(value, dict):
        return {name: tidy(one, name) for name, one in value.items()}
    if isinstance(value, list):
        return [tidy(one, key) for one in value]
    if isinstance(value, float):
        value = round(value, 2 if key == "at" else 5)
        return int(value) if value == int(value) else value
    if isinstance(value, str) and "{" in value:
        value = value.replace("+-", "-").replace("--", "+")
        assert len(value.encode()) < 256, (len(value), value)
    return value


def used_once_inline(doc):
    """A class one node names is that node's own style."""
    counts, nodes = {}, []

    def walk(node):
        nodes.append(node)
        name = node.get("class")
        for picked in re.findall(r"[a-z_]+", name) if isinstance(name, str) else ():
            counts[picked] = counts.get(picked, 0) + 1
        for child in node.get("children", ()):
            walk(child)
    walk(doc["root"])
    for node in nodes:
        name = node.get("class")
        if name in doc["classes"] and counts[name] == 1 and f"{name}0" not in doc["classes"]:
            node["style"] = doc["classes"].pop(node.pop("class"))
    return doc


WIDE = {language: Glass(800, 480, 33, (44, 72), 40.83, 31, (645, 449), (38, 72), ((18.685, 5.847), (18.731, 5.847), (18.74, 5.83)), language) for language in ("en", "de")}
SQUARE = {language: Glass(480, 480, 22.5, (50, 63), 40.83, 31, (326, 446), (32, 64), ((18.685, 5.847), (18.731, 5.847), (18.86, 5.71)), language) for language in ("en", "de")}
STATE = {"now": 14.17, "look": 0, "turning": 0, "linked": 1, "heating": 1, "sun": 4.76, "use": 1.02,
         "s8": .5, "s10": 2.6, "s12": 4.4, "s14": 4.9, "s16": 3.2, "s18": .2,
         "u0": .4, "u3": .3, "u6": 1.2, "u9": .7, "u12": 1.6, "u15": .8, "u18": 2.4, "u21": 1.2,
         "sun_next": 1.1, "far": 2.83, "go": 0, "f": 0, "above": 0, "below": 0,
         "b0": 48, "b6": 22, "b12": 82, "b18": 90, "car": 46, "car_goal": 80, "car_rate": 0, "car_from": 12, "car_full": 12, "car_mode": 0, "bank_fills": 1, "bank_until": 15.7, "rain_at": 19, "kitchen_w": 1, "locked": 1, "target": 21.5, "inside": 20.8,
         "living_t": 20.8, "kitchen_t": 19.6, "upper_t": 18.2, "sun_today": 21.4, "sun_tomorrow": 31.2,
         **{f"{room}_{letter}": hour for room, hours in ROOMS.items() for letter, hour in zip("cd", hours)}, **{f"{room}_on": 0 for room in ROOMS}}


DUSK_STATE = {**STATE, "now": 19.5, "sun": .05, "use": 1.8, "living_on": 1, "kitchen_on": 1, "upper_on": 1, "hall_on": 1, "bank_fills": 0, "bank_until": 5.2, "rain_at": 23}


def build(glass, name):
    return lambda: used_once_inline(tidy(glass.screen_doc(name)))


if __name__ == "__main__":
    sys.exit(main(__file__, build(WIDE["en"], "sundial_house"), STATE, docs={"square": build(SQUARE["en"], "sundial_house_square"), "de": build(WIDE["de"], "sundial_house_de"), "square-de": build(SQUARE["de"], "sundial_house_square_de")}, extra={
        "sundial_house-dusk.state.json": DUSK_STATE,
        "sundial_house-noon.state.json": {**STATE, "now": 12.5, "sun": 4.53, "use": 1.47, "heating": 0, "kitchen_w": 0},
        "sundial_house-tomorrow.state.json": {**DUSK_STATE, "f": 3, "below": 3, "go": 1, "far": 16, "car_mode": 2, "car_from": 33.2, "car_rate": 8, "car_full": 37.45},
        "sundial_house-away.state.json": {**STATE, "linked": 0},
    }))
