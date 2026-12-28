// Wild food primer by US region: safe beginner foods and the deadly look-alikes.
// Text can't replace seeing a plant with someone who knows it. Deliberately short:
// deadly look-alikes first, then a handful of easy foods with no deadly twin
// here. Text can't replace seeing a plant with someone who knows it.
export const PLANT_RULES = `
<details class="hRow emer"><summary><b>⚠️ Read first: everything here is at your own risk</b><em>Poison Help: 1-800-222-1222 · if in doubt, don't eat it</em></summary><div class="hamCard emer">
<p class="small">Pick your region above. Seasons and plants vary within a region too, so verify everything locally. <b>Suspected poisoning: call Poison Help, 1-800-222-1222</b> (24/7, US), or 911 if they're having seizures, trouble breathing or passing out.</p>
<ul class="small">
<li><b>If you're not 100% sure, don't eat it.</b> Being hungry for a few days won't hurt you. The wrong plant can kill you in hours.</li>
<li><b>Never eat wild mushrooms</b> in a survival situation. Deadly ones look like edible ones, and the poison doesn't show symptoms until it's too late to treat.</li>
<li><b>Skip the whole carrot family</b> (white umbrella-shaped flower clusters, like Queen Anne's lace). Water hemlock and poison hemlock are in it, and both have killed foragers who were sure they had wild carrot.</li>
<li><b>Check every feature</b>, every time, not just one. Learn each plant in person, in every season, before you ever need it. Nature centers and university extension offices run foraging walks.</li>
<li><b>Stay clean:</b> avoid roadsides, ditches, farm field edges and polluted water (spray and runoff).</li>
<li><b>Test small:</b> eat only a small amount of a new food the first time and wait a day.</li>
<li><b>Fish, small game and stored food</b> give far more calories than wild plants. Plants are a supplement.</li>
</ul></div></details>`;

// level: 'deadly' | 'caution'
const AVOID_GL = [
  { name: 'Water hemlock', level: 'deadly', looks: 'Wild carrot, wild parsnip, wild celery, elderberry flowers',
    id: 'Wet ground: ditches, marshes, stream banks. Grows up to about 6–7 ft. Smooth, hollow stem, often streaked or blotched purple. White umbrella-shaped flower clusters in summer. The root base has hollow chambers with cross walls when you slice it lengthwise.',
    why: 'Considered the most poisonous plant in North America. A bite of root can kill an adult; it causes violent seizures. <b>Don\'t even handle the root without gloves.</b>' },
  { name: 'Poison hemlock', level: 'deadly', looks: 'Wild carrot (Queen Anne\'s lace), parsley',
    id: 'Tall (up to 8 ft), smooth hollow stem with <b>purple blotches</b>, no hairs. Leaves are lacy like a fern. White umbrella-shaped flower clusters. Crushed leaves smell musty or "mousy."',
    why: 'All parts are deadly; it paralyzes breathing. Queen Anne\'s lace has a <b>hairy</b> stem with no purple. With a hemlock nearby, though, don\'t risk any of the carrot family.' },
  { name: 'Moonseed', level: 'deadly', looks: 'Wild grapes',
    id: 'A climbing vine with <b>no tendrils</b>. Leaf edges are smooth, not toothed. Each berry holds <b>one flat, crescent-moon-shaped seed</b>.',
    why: 'The berries are poisonous and can kill. Wild grapes have forked tendrils, toothed leaves and 2–4 round seeds per grape. <b>Always cut one open and check the seeds.</b>' },
  { name: 'Yew', level: 'deadly', looks: 'Pine, hemlock tree, balsam fir (for "needle tea")',
    id: 'A shrub or small tree with flat, dark-green needles growing singly, not in bundles. Soft red berry-like cup with a dark seed inside. Common in landscaping everywhere; native yews grow wild in northern and western forests.',
    why: 'Needles and seeds can stop the heart. Pine needles grow in <b>bundles of 2–5</b> joined at the base; yew needles never do.' },
  { name: 'Baneberry (doll\'s eyes)', level: 'deadly', looks: 'Any red or white berry',
    id: 'A woodland plant about 2 ft tall. Clusters of shiny white berries with a black dot (like doll\'s eyes), or bright red berries, on thick stalks.',
    why: 'The berries can cause cardiac arrest. As a rule, skip white berries entirely and any red berry you can\'t name.' },
  { name: 'Nightshades', level: 'caution', looks: 'Small tomatoes, blueberries',
    id: 'Bittersweet nightshade: a vine with purple star-shaped flowers and berries that turn green, then bright red. Black nightshade: small black berries in clusters.',
    why: 'Unripe berries and the leaves are toxic. Wild blueberries have a <b>five-pointed crown</b> on the end of the berry and grow on low shrubs.' },
  { name: 'Poison sumac', level: 'caution', looks: 'Staghorn sumac (edible)',
    id: 'Grows in swamps and bogs. Smooth leaflet edges, red leaf stems, and <b>white or grayish drooping</b> berries.',
    why: 'Causes a severe rash, worse than poison ivy. Edible staghorn sumac grows in dry, open ground and has <b>red, fuzzy, upright</b> cone-shaped clusters.' },
  { name: 'Blue flag / yellow iris', level: 'caution', looks: 'Young cattails',
    id: 'Flat, sword-like leaves fanned out in one plane, clamping over each other. Blue or yellow iris flowers. No brown "corn dog" spike.',
    why: 'All parts are toxic. Only harvest cattail where you can see last year\'s brown spikes standing in the same patch.' },
  { name: 'All wild mushrooms', level: 'deadly', looks: 'Edible mushrooms',
    id: 'Death caps and destroying angels (Amanita) grow across North America. They\'re white or pale, with a ring on the stem and a cup at the base, often buried.',
    why: 'One cap can destroy your liver; symptoms start 6–12+ hours later, after the damage is done. <b>No mushrooms. Period.</b>' },
];

const EAT_GL = [
  { name: 'Cattail', season: 'All year', where: 'Marshes, pond and ditch edges (clean water only)',
    id: 'Tall, flat-but-rounded leaves wrap around each other at the base (round in cross-section, not a flat fan). The brown "corn dog" seed spike, or last year\'s spike, is in the same patch.',
    eat: '<b>Spring:</b> peel young shoots and eat the white core raw or cooked (tastes like cucumber). <b>Early summer:</b> boil the green flower spikes and eat like corn. Yellow pollen works as flour. <b>Fall–winter:</b> roots are full of starch; mash them in water and let the starch settle out.',
    mistake: 'Iris (above). No spike nearby means skip it.' },
  { name: 'Dandelion', season: 'Spring–fall', where: 'Lawns, fields, anywhere',
    id: 'One yellow flower per <b>hollow, leafless</b> stem with milky sap. Deeply toothed leaves in a flat rosette, no hairs.',
    eat: 'All of it. Young leaves raw (bitter later; boiling helps), flowers raw or fried, roots roasted.',
    mistake: 'Look-alikes like cat\'s ear and chicory are harmless but have hairy or branched stems. Avoid sprayed lawns.' },
  { name: 'Raspberries & blackberries', season: 'July–August', where: 'Woods edges, clearings, roadsides',
    id: 'Thorny canes. Berries made of many small bumps. Raspberries come off the plant <b>hollow</b> like a thimble; blackberries keep a solid core.',
    eat: 'Raw. Young leaves make tea.',
    mistake: 'No dangerous bumpy-berry look-alikes in this region. Still avoid sprayed roadsides.' },
  { name: 'Wild strawberry', season: 'June', where: 'Sunny fields, trail edges',
    id: 'Leaves in groups of 3, toothed. White flowers with 5 petals. Tiny red berries with seeds <b>sunk into</b> the surface, hanging down.',
    eat: 'Raw berries; the leaves make tea.',
    mistake: 'Mock strawberry has yellow flowers and bland berries pointing up. Not dangerous, just useless.' },
  { name: 'Wild blueberries', season: 'July–August', where: 'Sandy, acidic pine woods and barrens',
    id: 'Low shrubs. Blue berries with a <b>five-pointed crown</b> on the end and many tiny soft seeds.',
    eat: 'Raw, any amount.',
    mistake: 'Nightshade berries have no crown. If there\'s no crown, don\'t eat it.' },
  { name: 'Wild grapes', season: 'September–October', where: 'Climbing trees and fences, river edges',
    id: 'Woody climbing vine with <b>forked tendrils</b>. Toothed, heart-shaped leaves. Grapes have <b>2–4 round or teardrop seeds</b>.',
    eat: 'Raw (sour), juice, jelly. Young leaves can be cooked.',
    mistake: '<b>Moonseed</b> (deadly): no tendrils, smooth leaf edges, one crescent-shaped seed. Cut a grape open every time.' },
  { name: 'Staghorn sumac', season: 'Late summer–fall', where: 'Dry, open ground, road cuts, field edges',
    id: 'A shrub or small tree with fuzzy branches like deer antlers. Long leaves with toothed leaflets. <b>Red, fuzzy, upright</b> cone-shaped berry clusters.',
    eat: 'Soak the clusters in <b>cold</b> water for 15 minutes, rub them, then strain through a cloth. It makes a lemony "sumac-ade" rich in vitamin C.',
    mistake: 'Poison sumac: white drooping berries, in swamps. Red and upright means OK.' },
  { name: 'Acorns', season: 'September–October', where: 'Oak woods everywhere',
    id: 'Nuts with a scaly cap. White oak (rounded leaf lobes) acorns are less bitter than red oak (pointed lobes).',
    eat: 'Shell, crush and <b>leach out the bitterness</b>: boil and change the water until it tastes mild, or soak for days in cold water changed often. Then roast or make into flour. Very calorie-dense.',
    mistake: 'Eating them raw or unleached: bitter tannins upset the stomach and block nutrition.' },
  { name: 'Black walnut & hickory', season: 'September–October', where: 'Woods, field edges, farmyards',
    id: 'Black walnut: a round green husk the size of a tennis ball, and a strong smell when crushed. Shagbark hickory: bark peeling off in long strips, nuts in a 4-part husk.',
    eat: 'Remove the husk, dry the nuts, then crack them. The nutmeats are among the best wild calories you can get.',
    mistake: 'Walnut husks stain skin dark for days, so wear gloves. Throw out moldy or dark nuts.' },
  { name: 'White pine needle tea', season: 'All year', where: 'Pine woods',
    id: 'Soft needles in <b>bundles of 5</b> (one per letter of "W-H-I-T-E"), 3–5 inches long, with a bluish tint.',
    eat: 'Chop a handful of needles and steep in hot water, not boiling, for about 10 minutes. It\'s a source of vitamin C.',
    mistake: 'Yew (single flat needles, red berries) is deadly. Skip it if you\'re pregnant, and skip sprayed or decorative trees.' },
  { name: 'Fish & small game', season: 'All year', where: 'Lakes, rivers, woods',
    id: '—',
    eat: 'Far more calories than any plant. Cook all fish and game thoroughly. Rabbit alone lacks fat, so add nuts or other fat. Follow your state\'s fishing and hunting rules unless it\'s truly life or death.',
    mistake: 'Undercooked wild meat and fish carry parasites. Also, a dead animal you didn\'t kill may have been sick.' },
];


const H = (name, level, looks, id, why) => ({ name, level, looks, id, why });
const E = (name, season, where, id, eat, mistake) => ({ name, season, where, id, eat, mistake });
const byName = (list, n) => list.find(x => x.name === n);
const WATER_HEM = byName(AVOID_GL, 'Water hemlock'), POISON_HEM = byName(AVOID_GL, 'Poison hemlock'), MUSH = byName(AVOID_GL, 'All wild mushrooms'), YEW = byName(AVOID_GL, 'Yew'), NIGHT = byName(AVOID_GL, 'Nightshades'), BANE = byName(AVOID_GL, 'Baneberry (doll\'s eyes)'), IRIS = byName(AVOID_GL, 'Blue flag / yellow iris'), MOON = byName(AVOID_GL, 'Moonseed');
const CATTAIL = byName(EAT_GL, 'Cattail'), DANDY = byName(EAT_GL, 'Dandelion'), BRAMBLE = byName(EAT_GL, 'Raspberries & blackberries'), ACORN = byName(EAT_GL, 'Acorns'), NUTS = byName(EAT_GL, 'Black walnut & hickory'), FISH = byName(EAT_GL, 'Fish & small game'), STRAW = byName(EAT_GL, 'Wild strawberry'), GRAPE = byName(EAT_GL, 'Wild grapes');

const DEATH_CAMAS = H('Death camas', 'deadly', 'Wild onion, wild garlic, camas, sego lily',
  'Grass-like leaves from a small bulb, like an onion. Cream-white star-shaped flowers in a spike. <b>No onion smell</b> in any part.',
  'All parts are poisonous, and it grows right next to wild onions. Rule: <b>if it doesn\'t smell strongly of onion or garlic, it isn\'t one</b>. Wash your hands between plants so the smell doesn\'t carry over.');
const HELLEBORE = H('False hellebore (corn lily)', 'deadly', 'Ramps (wild leeks), skunk cabbage, hostas',
  'Wet ground. Large <b>pleated, ribbed</b> leaves spiraling up a thick stem, 2–8 ft tall later. No onion smell.',
  'Slows the heart and drops blood pressure dangerously. Ramps have smooth, flat leaves and smell of onion.');
const JIMSON = H('Jimsonweed / datura', 'deadly', 'Any wild plant, morning glory; seeds look like seeds',
  'Big white or purple trumpet flowers. Spiny seed pods. Strong, unpleasant smell.',
  'Causes delirium, high fever and death. Every part is toxic, especially the seeds.');
const POKE = H('Pokeweed', 'caution', 'Grapes or berries (berries); greens (young shoots)',
  'Tall (to 10 ft) with smooth red-purple stems. Big leaves. Drooping clusters of dark purple berries.',
  'Berries, roots and older plants are poisonous. Traditional "poke sallet" uses only young shoots boiled in two or more changes of water. Skip it in a survival situation.');
const OLEANDER = H('Oleander', 'deadly', 'Ornamental shrub (people burn it or use sticks as skewers)',
  'An evergreen shrub with narrow leathery leaves and pink, white or red flowers. Common in yards and highway medians in warm states.',
  'Very small amounts stop the heart. <b>Never use the branches for cooking skewers, and never burn it</b>: the smoke is toxic too.');
const CASTOR = H('Castor bean', 'deadly', 'Ornamental; seeds look like beans',
  'A tall plant with big star-shaped leaves, often reddish, and spiny seed pods. Mottled bean-like seeds.',
  'The seeds contain ricin. A few chewed seeds can kill.');
const FOXGLOVE = H('Foxglove', 'deadly', 'Comfrey, borage, mullein leaves',
  'Fuzzy leaves in a rosette the first year. In year two, a tall spike of purple, pink or white bell-shaped flowers.',
  'Contains heart drugs (digitalis). Leaf rosettes are mistaken for comfrey. Leave fuzzy leaves alone.');
const MONKS = H('Monkshood & larkspur', 'deadly', 'Other wildflowers or greens',
  'Mountain meadows and stream banks. Monkshood: hooded blue-purple flowers. Larkspur: spurred blue flowers and finely divided leaves.',
  'Both are seriously toxic. Don\'t eat mountain greens you can\'t identify.');
const SHELLFISH = H('Shellfish during toxic blooms', 'deadly', 'Clams, mussels, oysters, scallops',
  'Looks and tastes completely normal. The toxin comes from algae in the water.',
  'Paralytic shellfish poison is <b>not destroyed by cooking or freezing</b> and can stop your breathing. Only harvest where your state\'s shellfish safety map says the beach is open that day. Also avoid crab guts and "butter."');
const DESERT_TOBACCO = H('Tree tobacco', 'deadly', 'Edible greens',
  'A thin, fast-growing shrub or small tree with bluish-green, rubbery leaves and yellow tube-shaped flowers. Desert washes and roadsides.',
  'The leaves contain anabasine. People have died after cooking them as greens.');

const WILD_ONION = E('Wild onion & garlic', 'Spring', 'Fields, prairies, open woods',
  'Grass-like or flat leaves. Round clusters of small white, pink or purple flowers. <b>Strong onion or garlic smell</b> when crushed, every time.',
  'Leaves, bulbs and flowers, raw or cooked, like scallions.',
  'Death camas and (in the East) false hellebore look similar but have no onion smell. Crush and smell <b>each plant</b>, not just the first.');
const PRICKLY = E('Prickly pear cactus', 'Pads: spring · Fruit: late summer–fall', 'Deserts, dry plains, sandy coasts',
  'Flat, paddle-shaped green pads with spines and tiny hair-like bristles (glochids). Red or purple egg-shaped fruit (tunas).',
  'Use tongs or a thick cloth. Burn or scrape off all spines and bristles, then peel. Young pads (nopales) can be sliced and cooked; ripe fruit can be eaten raw or juiced.',
  'The tiny bristles are the real hazard: they lodge in your skin, lips and throat. Remove them all before eating.');
const MESQUITE = E('Mesquite pods', 'Early summer', 'Desert washes, grasslands',
  'A thorny tree or shrub with feathery leaves. Long, bean-like pods that ripen tan to reddish and dry and brittle.',
  'Chew ripe pods for their sweetness, or grind the whole dry pods into flour.',
  'Only pick dry pods <b>off the tree</b>, never off the ground, and before the rainy season. Damp or moldy pods can carry toxic aflatoxin mold.');
const PINYON = E('Pine nuts (pinyon & others)', 'Fall', 'Pinyon-juniper hills, mountain pine forests',
  'Pinyon pine: a short, bushy pine with short needles in bundles of 1–2 and small, roundish cones with large seeds.',
  'Roast the cones by a fire until they open, or knock them open. Shell the seeds and eat them raw or roasted. They\'re very high in calories.',
  'Yew is not a pine: its flat single needles and red berries are deadly. Real pines have needles in bundles.');
const YUCCA = E('Banana yucca', 'Flowers: spring · Fruit: summer', 'Southwest deserts and grasslands',
  'A rosette of stiff, sword-like leaves. A tall stalk of waxy white flowers, then fat green banana-shaped fruit.',
  'Flowers and fruit, cooked (roast the fruit; boil the flowers). Some people find the raw flowers bitter.',
  'Don\'t eat the roots, which are soapy (used as soap), or the leaves.');
const CHOLLA = E('Cholla buds', 'Spring', 'Sonoran and Mojave deserts',
  'Branching cactus with cylinder-shaped joints. Flower buds form at the branch tips.',
  'Pick the buds with tongs, remove all spines (roll them in gravel or brush them), then boil or roast.',
  'The spines detach easily and are barbed. Always use tongs.');
const PURSLANE = E('Purslane', 'Summer', 'Gardens, sidewalk cracks, disturbed ground (nationwide)',
  'A low, sprawling plant with thick, reddish, juicy stems and small, paddle-shaped fleshy leaves. Tiny yellow flowers. Clear sap.',
  'Raw or cooked, like spinach. Mildly lemony.',
  'Spurge looks similar but has thin, wiry stems and <b>milky white sap</b>. If the sap is milky, don\'t eat it.');
const PERSIMMON = E('Wild persimmon', 'Fall (after frost)', 'Woods edges and old fields of the Southeast and lower Midwest',
  'A tree with blocky, dark, checkered bark. Orange fruit 1–2 inches across with a 4-part cap.',
  'Eat only when <b>very soft and wrinkly</b>. Spoon out the pulp and spit out the seeds.',
  'Unripe persimmons are intensely mouth-puckering. Not dangerous, just miserable.');
const PAWPAW = E('Pawpaw', 'Late summer–early fall', 'Shady river bottoms of the East and Southeast',
  'A small understory tree with big, drooping, tropical-looking leaves. Green, potato-shaped fruit, in clusters.',
  'Eat the soft, custard-like pulp when the fruit gives slightly, like a ripe avocado.',
  'Don\'t eat the skin or the large seeds. Some people get an upset stomach, so try a little first.');
const MUSCADINE = E('Muscadine & wild grapes', 'Late summer–fall', 'Southeast woods, fence rows',
  'Climbing vine with tendrils and toothed, rounded leaves. Thick-skinned grapes, bronze to purple, often borne singly or in small clusters.',
  'Eat the pulp; spit out the seeds and thick skin if bitter.',
  '<b>Moonseed</b> (deadly) grows here too: no tendrils, smooth-edged leaves, one crescent-shaped seed. Cut one open.');
const MULBERRY = E('Mulberry', 'Late spring–early summer', 'Yards, fence rows, woods edges (East and Midwest)',
  'A tree with glossy leaves, often mitten-shaped or lobed, and long blackberry-like fruit that turns white, red or dark purple when ripe.',
  'Raw, when fully ripe and soft.',
  'Unripe fruit and the leaves can upset your stomach. Ripe only.');
const PLUM = E('Wild plum & chokecherry', 'Summer', 'Fence rows, prairie edges, streams',
  'Wild plum: thorny thickets with small red-yellow plums. Chokecherry: a shrub with long hanging clusters of dark red to black cherries.',
  'Eat the plum and cherry flesh raw or cooked.',
  '<b>Spit out the pits; never crush or chew them.</b> Chokecherry pits, leaves and twigs contain cyanide compounds.');
const SUNCHOKE = E('Sunflower & sunchoke', 'Seeds: late summer · Tubers: fall–spring', 'Prairies, roadsides, field edges',
  'Wild sunflowers have yellow flower heads with dark centers. Sunchokes (Jerusalem artichokes) are tall sunflowers with knobby tubers underground.',
  'Roast the sunflower seeds. Sunchoke tubers can be eaten raw or cooked like potatoes.',
  'Sunchokes cause a lot of gas if you\'re not used to them. Start small.');
const ROSEHIP = E('Wild rose hips', 'Fall–winter', 'Thickets, mountain slopes (nationwide)',
  'Thorny shrubs with 5-petal pink flowers. Red-orange hips stay on the branches into winter.',
  'Split them and scrape out the hairy seeds, then eat the shell or steep it as tea. Very high in vitamin C.',
  'The seed hairs irritate your mouth and gut, so remove them.');
const HUCK = E('Huckleberries & blueberries', 'Summer', 'Mountain forests, northern woods, bogs',
  'Low to medium shrubs. Blue, purple or red berries, many with a small <b>crown</b> on the end and lots of tiny seeds.',
  'Raw, any amount.',
  'Avoid any berry without that crown or with only a few big seeds. Baneberry and nightshade berries look different but grow nearby.');
const THIMBLE = E('Thimbleberry & salmonberry', 'Early–mid summer', 'Forest edges, stream sides (mountains, Pacific Coast)',
  'Thimbleberry: big soft maple-like leaves, no thorns, red cap-shaped berries. Salmonberry: prickly canes, orange-red raspberry-like berries.',
  'Raw.',
  'No dangerous look-alikes in this family. They\'re all bumpy berries that come off like a cap.');
const SERVICE = E('Serviceberry (saskatoon)', 'Early summer', 'Woods edges, mountain slopes (nationwide)',
  'A shrub or small tree with white spring flowers. Purple-blue berries like small blueberries, with a crown on the end.',
  'Raw or dried.', 'Seeds contain small amounts of cyanide compounds; eating whole berries is fine, but don\'t grind large amounts of seeds.');
const NETTLE = E('Stinging nettle', 'Spring', 'Moist woods, stream banks (nationwide)',
  'Upright plant, 2–6 ft, with toothed, heart-shaped leaves in pairs and stinging hairs. Touching it stings.',
  'Pick young tops with gloves. <b>Cooking or drying removes the sting.</b> Eat like spinach or steep as tea. Very nutritious.',
  'Never eat it raw. Older plants (after flowering) get gritty.');
const MINER = E('Miner\'s lettuce', 'Late winter–spring', 'Shady, moist ground on the Pacific Coast and in the West',
  'Small rounded leaves that fuse around the stem like a cup, with tiny white flowers in the middle.',
  'Raw or cooked, like lettuce.', 'Distinctive cup shape. Avoid places where dogs or livestock frequent.');
const FIREWEED = E('Fireweed', 'Spring–summer', 'Burned areas, clearings, mountains, the North',
  'A tall stalk of magenta-pink 4-petal flowers. Narrow willow-like leaves with veins that loop at the edges.',
  'Peel young shoots and eat raw or cooked. Flowers are edible; leaves make tea.',
  'Older stems are bitter and tough.');
const SALAL = E('Salal & Oregon grape', 'Late summer', 'Pacific Northwest forests',
  'Salal: a shrub with leathery oval leaves and dark blue-black berries. Oregon grape: holly-like spiny leaves and dusty blue berry clusters.',
  'Salal berries are sweet raw. Oregon grape is very sour: better as juice or jelly.',
  'Don\'t confuse Oregon grape with holly, whose red berries are toxic.');
const KUDZU = E('Kudzu', 'Spring–summer', 'Southeast roadsides and forest edges',
  'A vine that smothers everything, with leaves in 3 large hairy leaflets and purple, grape-scented flower clusters.',
  'Young leaves and shoot tips cooked like greens; flowers raw or as jelly; the starchy roots can be cooked.',
  'Often sprayed with herbicide along roads. Poison ivy also has 3 leaflets, but they\'re smooth, not hairy, and kudzu leaves are much larger.');
const CHICK = E('Chickweed & lamb\'s quarters', 'Spring–fall', 'Gardens, fields, disturbed ground (nationwide)',
  'Chickweed: low, sprawling, small pointed leaves, tiny white star flowers, and a single line of hairs along the stem. Lamb\'s quarters: upright, with diamond-shaped leaves covered in white powder underneath.',
  'Both raw or cooked, like spinach.',
  'Lamb\'s quarters can build up nitrates in heavily fertilized ground. Eat in moderation and pick away from farm fields.');

export const REGIONS = [
  { id: 'ne', name: 'Great Lakes & Northeast', states: 'WI, MI, MN, IL, IN, OH, PA, NY, New England, NJ',
    safe: [CATTAIL, DANDY, BRAMBLE, STRAW, byName(EAT_GL, 'Wild blueberries'), GRAPE, byName(EAT_GL, 'Staghorn sumac'), ACORN, NUTS, byName(EAT_GL, 'White pine needle tea'), WILD_ONION, NETTLE, ROSEHIP, MULBERRY, FISH],
    hazards: [WATER_HEM, POISON_HEM, MOON, YEW, BANE, NIGHT, byName(AVOID_GL, 'Poison sumac'), IRIS, HELLEBORE, POKE, MUSH] },
  { id: 'se', name: 'Southeast', states: 'VA, NC, SC, GA, FL, AL, MS, TN, KY, AR, LA, East TX',
    safe: [MUSCADINE, PERSIMMON, PAWPAW, BRAMBLE, MULBERRY, CATTAIL, DANDY, CHICK, WILD_ONION, KUDZU, ACORN, NUTS, PURSLANE, FISH],
    hazards: [WATER_HEM, POISON_HEM, MOON, POKE, JIMSON, HELLEBORE, OLEANDER, CASTOR, NIGHT, IRIS, MUSH] },
  { id: 'plains', name: 'Great Plains & Midwest', states: 'ND, SD, NE, KS, OK, IA, MO, central & North TX',
    safe: [PLUM, SUNCHOKE, MULBERRY, BRAMBLE, WILD_ONION, CATTAIL, DANDY, PURSLANE, CHICK, ROSEHIP, PRICKLY, ACORN, NUTS, FISH],
    hazards: [WATER_HEM, POISON_HEM, DEATH_CAMAS, JIMSON, MOON, POKE, NIGHT, IRIS, MUSH] },
  { id: 'sw', name: 'Southwest deserts', states: 'AZ, NM, southern NV, southern UT, SE California, West TX',
    safe: [PRICKLY, MESQUITE, PINYON, YUCCA, CHOLLA, PURSLANE, CATTAIL, WILD_ONION, FISH],
    hazards: [JIMSON, DESERT_TOBACCO, OLEANDER, CASTOR, POISON_HEM, WATER_HEM, DEATH_CAMAS, MUSH] },
  { id: 'mtn', name: 'Rocky Mountains & Great Basin', states: 'CO, WY, MT, ID, UT, NV, eastern OR & WA',
    safe: [HUCK, SERVICE, THIMBLE, STRAW, BRAMBLE, ROSEHIP, PINYON, FIREWEED, NETTLE, WILD_ONION, CATTAIL, DANDY, FISH],
    hazards: [WATER_HEM, POISON_HEM, DEATH_CAMAS, HELLEBORE, MONKS, BANE, YEW, NIGHT, MUSH] },
  { id: 'pac', name: 'Pacific Coast', states: 'WA, OR, CA (coast & mountains), and similar parts of AK',
    safe: [THIMBLE, HUCK, SALAL, BRAMBLE, MINER, NETTLE, FIREWEED, ROSEHIP, CATTAIL, DANDY, ACORN, FISH],
    hazards: [SHELLFISH, WATER_HEM, POISON_HEM, DEATH_CAMAS, FOXGLOVE, HELLEBORE, YEW, OLEANDER, CASTOR, BANE, MUSH] },
];

// rough region from GPS
export function regionFor(lat, lon) {
  if (lat == null) return 'ne';
  if (lon < -116.5 && lat > 32) return lat < 35 && lon > -117.6 ? 'sw' : 'pac';
  if (lon < -103) return (lat < 37.5 && lon > -116.5) ? 'sw' : 'mtn';
  if (lon < -94.5) return lat < 32.5 && lon < -100 ? 'sw' : 'plains';
  if (lat < 36.6) return 'se';
  if (lat < 39.5 && lon < -78) return lat < 37.5 ? 'se' : 'ne';
  return 'ne';
}

const hazRow = p => `<details class="pRow ${p.level}"><summary><span class="pDot"></span><b>${p.name}</b><em>looks like: ${p.looks}</em></summary><div class="gBody"><p><b>How to spot it:</b> ${p.id}</p><p><b>Why it matters:</b> ${p.why}</p></div></details>`;
const safeRow = p => `<details class="pRow eat"><summary><span class="pDot"></span><b>${p.name}</b><em>${p.season} · ${p.where}</em></summary><div class="gBody">${p.id !== '—' ? `<p><b>Identify:</b> ${p.id}</p>` : ''}<p><b>Eat:</b> ${p.eat}</p><p class="warnBox"><b>Common mistake:</b> ${p.mistake}</p></div></details>`;

export function plantsHtml(regionId, q) {
  const R = REGIONS.find(r => r.id === regionId) || REGIONS[0];
  const s = (q || '').toLowerCase(), m = o => !s || JSON.stringify(o).toLowerCase().includes(s);
  const safe = R.safe.filter(m), haz = R.hazards.filter(m);
  const open = s ? 'open' : '';
  return (s ? '' : PLANT_RULES) + `<p class="dim small">${R.states}</p>` +
    `<details class="pCat safe" ${open}><summary><span class="pBig">🟢</span><b>Safe to eat</b><em>${safe.length} beginner foods with no deadly twin in this region · tap to open</em></summary>${safe.map(safeRow).join('') || '<p class="dim">No matches.</p>'}</details>` +
    `<details class="pCat haz" ${open}><summary><span class="pBig">🔴</span><b>Hazardous</b><em>${haz.length} deadly or dangerous plants to know · tap to open</em></summary>${haz.map(hazRow).join('') || '<p class="dim">No matches.</p>'}</details>`;
}
