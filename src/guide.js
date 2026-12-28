// Offline survival guide. Written for quick reading under stress: short
// steps, numbers where they matter. Figures follow CDC/EPA (water), NWS (car
// in a winter storm), CDC/CPSC (generators) and Red Cross/AHA (first aid).
export const GUIDE = [
  {
    id: 'first', icon: '⚠️', title: 'First 5 minutes',
    html: `
<p><b>STOP:</b> <b>S</b>top, <b>T</b>hink, <b>O</b>bserve, <b>P</b>lan. Panic burns energy and causes mistakes. Sit for a minute first.</p>
<p><b>Priorities, in order.</b> Rough survival times are why:</p>
<ol>
<li><b>Immediate danger:</b> fire, traffic, water, falling trees, live wires. Get clear first.</li>
<li><b>Serious bleeding / not breathing:</b> see First aid.</li>
<li><b>Shelter and warmth:</b> in winter weather, cold can kill in <b>hours</b>. In extreme heat, so can heat.</li>
<li><b>Water:</b> you last about <b>3 days</b> without it, less in heat or hard work.</li>
<li><b>Food:</b> you can go about <b>3 weeks</b>. It's for morale and energy, not survival, at first.</li>
</ol>
<p><b>Tell someone.</b> Send a message on MeshCore (Public or your family channel), or see the Ham tab. Say who, where, what's wrong and what you need.</p>`,
  },
  {
    id: 'water', icon: '💧', title: 'Water',
    html: `
<p><b>How much:</b> plan on <b>1 gallon per person per day</b> for drinking and basic hygiene. Store at least 3 days; 2 weeks is better.</p>
<p><b>Hidden water at home</b> (when the taps stop):</p>
<ul>
<li>Water heater tank: 30–80 gal. Turn off the power or gas first, open the drain valve at the bottom, and let the sediment run off.</li>
<li>Toilet <b>tank</b> (not the bowl), if no cleaning tablets are in it.</li>
<li>Ice cubes, and the liquid in canned fruit and vegetables.</li>
</ul>
<p><b>Make it safe.</b> Let dirty water settle, then pour it through a cloth or coffee filter. Then:</p>
<table class="gTbl">
<tr><th>Boil (best)</th><td>Rolling boil for <b>1 minute</b> (3 minutes above 6,500 ft). Let it cool covered.</td></tr>
<tr><th>Bleach</th><td><b>Unscented</b> regular bleach only, no "splash-less" or scented. Stir, then wait <b>30 minutes</b>. It should smell faintly of chlorine. If not, add the same dose again and wait 15 more minutes.</td></tr>
<tr><th>6% bleach</th><td><b>2 drops</b> per quart · <b>8 drops</b> per gallon · ¼ tsp per 2 gallons</td></tr>
<tr><th>8.25% bleach</th><td><b>2 drops</b> per quart · <b>6 drops</b> per gallon · ⅛ tsp per 2 gallons</td></tr>
<tr><th>Cloudy or very cold water</th><td><b>Double</b> the bleach.</td></tr>
</table>
<p><b>Won't fix it:</b> boiling and bleach don't remove fuel, chemicals or salt. Don't drink floodwater that smells of gas or chemicals, even after treatment. Snow and ice are fine to melt, but still treat the water. Melt snow in a pot rather than eating it, which chills you.</p>`,
  },
  {
    id: 'shelter', icon: '🏠', title: 'Shelter & staying warm',
    html: `
<p><b>In cold weather, cold kills fastest.</b> The order is: get out of the wind, stay dry, get off the ground, then add heat.</p>
<ul>
<li><b>Ground steals the most heat.</b> Put something under you before anything else: a pad, branches, leaves, cardboard or a seat cushion, several inches thick.</li>
<li><b>Wet = cold.</b> Change out of wet clothes and avoid sweating: vent layers before you overheat. Cotton stays wet; wool and synthetics keep some warmth when damp.</li>
<li><b>Small is warm.</b> A small space you can heat with your body beats a big one. Cover your head and neck.</li>
<li><b>Outdoors:</b> use a windbreak (a log, rock or snowbank) plus a tarp or poncho angled against the wind. A thick debris pile of leaves and branches over a frame, crawled into, insulates surprisingly well.</li>
</ul>
<p><b>House without power in winter:</b></p>
<ul>
<li>Pick one interior room and close it off.</li>
<li>Hang blankets over the windows and doors.</li>
<li>Everyone sleeps in that room, in layers with hats on.</li>
<li>Drip the faucets so pipes don't freeze.</li>
</ul>
<p class="warnBox"><b>Carbon monoxide kills quietly.</b> Never run a generator, grill, camp stove or charcoal indoors, or in a garage, even with the door open. Keep generators <b>at least 20 feet</b> from doors, windows and vents. A CO alarm with batteries is worth more than anything else here. Headache, dizziness and nausea in several people at once means get outside now.</p>
<p><b>Stuck in your car in a snowstorm:</b></p>
<ul>
<li>Stay with the car. It's shelter, and it's easier for rescuers to find than you are.</li>
<li>Run the engine about <b>10 minutes each hour</b> for heat.</li>
<li>Make sure the <b>exhaust pipe is clear</b> of snow every time, and crack a downwind window while it runs.</li>
<li>Tie a bright (red) cloth to the antenna or door.</li>
<li>Move your arms and legs to stay warm. Take turns sleeping.</li>
</ul>`,
  },
  {
    id: 'fire', icon: '🔥', title: 'Fire',
    html: `
<p><b>Fire needs three things:</b> heat, fuel and air. Most failures come from not having enough small fuel ready.</p>
<p><b>Gather all three sizes first, then light:</b></p>
<ul>
<li><b>Tinder</b> (catches a spark or flame): dry grass, birch bark, cattail fluff, pine needles, dryer lint, cotton balls with petroleum jelly. Fill two big handfuls.</li>
<li><b>Kindling</b>, from pencil-lead to pencil thick: a big armful, dead and snappy. If it bends instead of snapping, it's too wet.</li>
<li><b>Fuel</b>, from wrist to arm thick: dead wood that's <i>standing</i> or hanging. Wood lying on the ground is often wet.</li>
</ul>
<p><b>Tips:</b></p>
<ul>
<li><b>Wet weather:</b> birch bark burns even damp. The inside of split dead wood is dry. Pine pitch (sticky resin) burns hot.</li>
<li><b>Build:</b> a tepee of kindling over the tinder, lit from the upwind side. Add fuel gradually, thin to thick. Don't smother it.</li>
<li><b>Sparks:</b> a ferro rod plus fine tinder works wet or cold. A lighter kept warm in an inside pocket works better than a cold one.</li>
<li><b>Heat:</b> a fire built against a rock or log wall reflects heat at you. A small fire close to you warms you better than a big one.</li>
</ul>
<p><b>Safety:</b></p>
<ul>
<li>Clear about 10 ft around the fire down to dirt, away from overhanging branches and tents.</li>
<li>Never leave it. To put it out: <b>drown it, stir it, feel it</b>. Out cold to the touch, not just no flames.</li>
<li>Check local burn restrictions (state forestry agency or fire department) before burning, especially in dry or windy weather. In wildfire country, don't burn at all during fire bans.</li>
</ul>`,
  },
  {
    id: 'food', icon: '🥫', title: 'Food',
    html: `
<ul>
<li><b>Order to eat:</b> fridge food first, then freezer, then shelf-stable.</li>
<li><b>Power out:</b> keep the fridge and freezer doors shut. A closed fridge stays cold about <b>4 hours</b>. A full freezer holds about <b>48 hours</b>, a half-full one about <b>24</b>. If in doubt about meat, dairy or leftovers, throw it out.</li>
<li><b>Ration?</b> Healthy adults can safely eat much less for a while. Don't ration children, pregnant or nursing women, or people who are sick. Do keep drinking water.</li>
<li><b>Stock foods</b> that need no cooking or water: canned meat and fish, peanut butter, nuts, granola and protein bars, crackers, canned fruit, dried fruit. A manual can opener matters.</li>
<li><b>Cook without power:</b> a camp stove or grill <b>outside only</b>. Canned food can be eaten cold.</li>
<li><b>Wild food:</b> don't eat plants, berries or mushrooms you can't identify with certainty. Many deadly North American plants and mushrooms look like edible ones (see Plants). Hunger is safer than poisoning.</li>
</ul>`,
  },
  {
    id: 'cook', icon: '🍲', title: 'Cooking & food safety without power',
    html: `
<p><b>Fridge and freezer</b> (keep the doors shut):</p>
<table class="gTbl">
<tr><th>Fridge</th><td>Safe about <b>4 hours</b>. After that, throw out meat, fish, eggs, milk and leftovers, or move them to a cooler with ice that keeps them at 40°F or below.</td></tr>
<tr><th>Full freezer</th><td>About <b>48 hours</b> (half full: about 24 hours).</td></tr>
<tr><th>Refreezing</th><td>OK if the food still has ice crystals or is 40°F or below.</td></tr>
<tr><th>Rule</th><td>Never taste-test. <b>When in doubt, throw it out.</b></td></tr>
</table>
<p><b>In winter</b> you can keep food in a cooler outside, in the shade and away from animals. A fridge thermometer tells you if it's really 40°F or below.</p>
<p><b>Staples without much fuel:</b></p>
<ul>
<li><b>White rice:</b> 1 cup rice to 2 cups water. Boil, cover, take it off the heat and let it sit 20 minutes. Uses little fuel.</li>
<li><b>Dry beans:</b> soak overnight (or boil 2 min then soak 1 hr), then simmer 1–2 hours. They use a lot of fuel, so canned beans are better if fuel is short. Never eat raw or undercooked kidney beans.</li>
<li><b>Oats:</b> pour boiling water over them, cover, and wait 5–10 minutes. Or soak them overnight in cold water.</li>
<li><b>Pasta:</b> bring water to a boil, add pasta, cover, turn off the heat and wait about 10 minutes.</li>
<li><b>Hay-box trick:</b> bring a pot to a boil, then wrap it in blankets or put it in a cooler. It keeps cooking for hours with no fuel.</li>
</ul>
<p><b>Fuel:</b> a 1-lb propane canister runs a camp stove for about 1–2 hours on high. Butane, white gas and wood all work. <b>Cook outdoors</b> or with a window open, and never use a charcoal grill indoors.</p>`,
  },
  {
    id: 'sanit', icon: '🚽', title: 'Toilets & hygiene',
    html: `
<p>When toilets can't flush, sickness from poor sanitation becomes the next emergency. Set this up on day one.</p>
<p><b>Toilet still works but won't flush:</b> line the bowl with two heavy garbage bags and use it like the bucket below. If you have spare water, pouring a bucket of it into the bowl (not the tank) flushes it.</p>
<p><b>Two-bucket toilet</b> (two 5-gallon buckets):</p>
<ul>
<li><b>Pee bucket:</b> no bag. Empty it outside onto a lawn or gravel, away from wells and streams, and rinse.</li>
<li><b>Poop bucket:</b> lined with 2 heavy-duty bags. Toilet paper goes in here. After each use, cover with a scoop of kitty litter, sawdust, wood pellets or wood ash, which cuts odor and flies.</li>
<li><b>When the poop bucket is full:</b> tie off the bags, then store them in a lidded trash can away from the house until pickup resumes.</li>
<li>Keep lids on, and use a bucket toilet seat if you have one.</li>
</ul>
<p><b>Handwashing is the big one:</b> set up a jug with a spigot, soap and a catch basin next to the toilet and another by the food area. Hand sanitizer (60%+ alcohol) works when hands aren't visibly dirty.</p>
<p><b>Dishes:</b> wash, rinse, then soak for 1 minute in 1 tsp unscented bleach per gallon of water, and air dry.</p>
<p><b>Stock up:</b> toilet paper, wet wipes, garbage bags and ties, kitty litter, gloves, soap, feminine supplies.</p>`,
  },
  {
    id: 'wx', icon: '🌪', title: 'Severe weather & disasters',
    html: `
<p><b>Tornado</b> (watch = possible, warning = take cover now):</p>
<ul>
<li>Go to the basement, or a small interior room on the lowest floor with no windows (closet, bathroom, hallway).</li>
<li>Get under something sturdy. Cover your head and neck. Wear shoes and a helmet if you have one.</li>
<li>Not under heavy things on the floor above, like a fridge or piano.</li>
<li><b>Mobile homes, sheds and tents are not safe:</b> leave early for a sturdy building.</li>
<li>Driving: get to a sturdy building if you can. Never shelter under an overpass.</li>
</ul>
<p><b>Blizzard / extreme cold:</b></p>
<ul>
<li>Stay home if you can. If you must drive, take the car kit and a full tank.</li>
<li>Stuck in the car: see Shelter.</li>
<li>Frostbite can start on exposed skin within minutes in severe wind chill. Cover all skin.</li>
<li>Keep pipes from freezing: drip faucets and open cabinet doors under sinks.</li>
<li>Shovel slowly. Shoveling heavy snow causes heart attacks.</li>
</ul>
<p><b>Ice storm / long power outage:</b></p>
<ul>
<li>Treat every downed line as live. Stay 30+ ft away and report it.</li>
<li>The CO rules apply (see Shelter): no generators or grills inside.</li>
<li>Check on neighbors, especially older people living alone.</li>
</ul>
<p><b>Flooding:</b></p>
<ul>
<li>Never drive or walk into moving or unknown-depth water. <b>Turn around, don't drown.</b> Just 6 inches of moving water can knock you down, and a foot can float a car.</li>
<li>Floodwater carries sewage and fuel. Treat it as contaminated.</li>
</ul>
<p><b>Thunderstorm:</b> when thunder roars, go indoors. Stay in for 30 minutes after the last thunder.</p>
<p><b>Extreme heat:</b></p>
<ul>
<li>Stay in shade or air conditioning in the hottest hours. Drink water before you're thirsty.</li>
<li>Never leave a child or pet in a parked car, even for a few minutes.</li>
<li><b>Heat stroke</b> (hot skin, confusion, fainting) is an emergency. Call for help and cool the person immediately: get them into shade, wet them down and fan them.</li>
</ul>
<p><b>Hurricane:</b></p>
<ul>
<li>Leave when officials tell you to evacuate. Know your route ahead of time.</li>
<li>If you stay: shelter in an interior room away from windows.</li>
<li>The storm surge and flooding kill more people than the wind, so use the flood rules above.</li>
</ul>
<p><b>Wildfire:</b></p>
<ul>
<li>Leave early. Don't wait for flames or an order if the fire is close.</li>
<li>Keep your go-bag and car ready during fire season.</li>
<li>For smoke, stay indoors with windows shut, and wear an N95 mask outside.</li>
</ul>
<p><b>Earthquake:</b></p>
<ul>
<li><b>Drop, Cover, Hold On:</b> get under a sturdy table and hold on until the shaking stops.</li>
<li>Stay away from windows. Don't run outside during the shaking.</li>
<li>Afterward, expect aftershocks. If you smell gas, shut it off at the meter and get out.</li>
</ul>`,
  },
  {
    id: 'ticks', icon: '🕷', title: 'Ticks & Lyme disease',
    html: `
<p>Lyme disease is most common in the Northeast and Upper Midwest, but ticks carry diseases across the US. Ticks can be active any time it's above about 40°F, not just in summer.</p>
<p><b>Prevent:</b> long pants tucked into socks, repellent (DEET or picaridin on skin, permethrin on clothes), and a full tick check after being outdoors (scalp, behind ears, armpits, waist, groin, behind knees). A shower soon after helps.</p>
<p><b>Remove a tick:</b></p>
<ol>
<li>Grip it with fine-tipped tweezers as close to the skin as possible.</li>
<li>Pull straight up with steady, even pressure. <b>Don't twist or jerk</b>, and don't squeeze the body.</li>
<li>Clean the spot and your hands with alcohol or soap and water.</li>
<li>No matches, petroleum jelly or nail polish.</li>
<li>If part of the mouth stays in, leave it. Your skin will push it out.</li>
</ol>
<p><b>Why it matters fast:</b> a tick usually has to be attached for <b>24–36 hours</b> to pass Lyme disease, so daily checks really work.</p>
<p><b>Watch for 30 days:</b> a spreading red rash (often a bullseye), fever, headache, fatigue or joint aches. Lyme disease treated early with antibiotics usually clears up fully. After a deer-tick bite, a doctor may give a single preventive antibiotic dose.</p>`,
  },
  {
    id: 'aid', icon: '🩹', title: 'First aid',
    html: `
<p class="dim small">Not a substitute for training. A Red Cross first aid & CPR class takes an afternoon.</p>
<p><b>Severe bleeding</b> (spurting, pooling, soaking through):</p>
<ol>
<li>Press hard, directly on the wound, with cloth or your hand. Keep pressing; don't peek.</li>
<li>Arm or leg, and it doesn't stop: use a <b>tourniquet</b> 2–3 inches above the wound, not on a joint. Tighten until the bleeding stops; it will hurt. Note the time.</li>
<li>Wound on the neck, groin or armpit: pack it tightly with cloth and hold hard pressure.</li>
<li>Keep them warm and lying down.</li>
</ol>
<p><b>Not breathing / no pulse (CPR):</b> push hard and fast in the center of the chest, about 2 inches deep, 100–120 a minute (the beat of "Stayin' Alive"). Don't stop until help arrives or they wake.</p>
<p><b>Hypothermia</b> ("umbles": stumbles, mumbles, fumbles, grumbles):</p>
<ul>
<li>Signs: shivering and confusion. Shivering that <b>stops</b> while the person is still cold is a bad sign.</li>
<li>Get them out of the wind, swap wet clothes for dry, and put insulation under and around them.</li>
<li>Warm the core first: chest, armpits, groin (warm water bottles wrapped in cloth, or body to body).</li>
<li>Warm sweet drinks only if they're fully alert. Handle them gently. No alcohol.</li>
</ul>
<p><b>Frostbite</b> (white or waxy, numb skin):</p>
<ul>
<li>Don't rub it.</li>
<li>Rewarm only when it won't refreeze, using warm (not hot) water.</li>
</ul>
<p><b>Burns:</b> cool with clean cool running water for at least 10 minutes. No ice, butter or ointment. Cover loosely with a clean cloth.</p>
<p><b>Broken bones:</b> splint them in the position found, using sticks or rolled magazines padded and tied above and below the break.</p>`,
  },
  {
    id: 'signal', icon: '🧭', title: 'Signaling & finding your way',
    html: `
<ul>
<li><b>Three of anything means "help":</b> 3 whistle blasts, 3 fires in a triangle, 3 rock piles, 3 flashes. A whistle carries much farther than your voice and saves energy.</li>
<li><b>Be big and bright:</b> spread something colorful in the open, or flash a mirror or phone screen at aircraft. Smoke shows up by day, fire at night.</li>
<li><b>Lost?</b> Stop and stay put, especially if anyone knows your plans. Searchers find people who stay put faster. Leave a note or arrow if you must move.</li>
<li><b>Directions without a compass:</b> the sun rises roughly east and sets roughly west. At midday anywhere in the US, it's due south.</li>
<li><b>Shadow-stick method:</b> mark a stick's shadow tip, wait 15 minutes, mark it again. The line from the first mark to the second points roughly east.</li>
<li><b>At night:</b> the North Star sits off the end of the Big Dipper's cup.</li>
<li><b>Phone:</b> GPS works with no cell service. Meshscout's map shows your dot even offline (map tiles you've already viewed may be cached).</li>
</ul>`,
  },
  {
    id: 'comms', icon: '📡', title: 'Family comms plan',
    html: `
<p>Agree on this <b>before</b> anything happens, and write it down.</p>
<p><b>Plan in layers (PACE):</b></p>
<table class="gTbl">
<tr><th>Primary</th><td>Cell calls</td></tr>
<tr><th>Alternate</th><td>Text messages (they often get through when calls don't)</td></tr>
<tr><th>Contingency</th><td>MeshCore: your private family channel, then Public</td></tr>
<tr><th>Emergency</th><td>Ham: nearest repeater (Ham tab), then 146.520 simplex</td></tr>
</table>
<p><b>Also agree on:</b></p>
<ul>
<li><b>Check-in times:</b> for example, radios on for 10 minutes at the top of every hour, to save batteries.</li>
<li><b>Meeting places:</b> one near home, one outside the neighborhood, and a farther one (a relative's or friend's place out of the area).</li>
<li><b>An out-of-state contact</b> everyone calls or texts to report in. Long-distance often works when local doesn't.</li>
<li><b>Keep messages short:</b> who, where, OK or not, and what's next.</li>
</ul>`,
  },
  {
    id: 'kits', icon: '🎒', title: 'Kits checklist',
    html: `
<p><b>Home (aim for 2 weeks):</b></p>
<ul>
<li>Water: 1 gal per person per day.</li>
<li>Food that needs no cooking, plus a manual can opener.</li>
<li>Prescriptions and glasses.</li>
<li>First aid kit and a tourniquet.</li>
<li>Flashlights, headlamps and batteries.</li>
<li>Battery or crank radio with NOAA weather.</li>
<li>A CO alarm with batteries.</li>
<li>Unscented bleach.</li>
<li>Garbage bags and wet wipes, for sanitation.</li>
<li>Cash.</li>
<li>Copies of IDs and insurance papers.</li>
<li>Pet food.</li>
</ul>
<p><b>Car (winter):</b></p>
<ul>
<li>Blankets or sleeping bag, hat, gloves and boots.</li>
<li>Shovel, plus sand or kitty litter for traction.</li>
<li>Jumper cables or a jump pack, ice scraper.</li>
<li>Flashlight.</li>
<li>Water and high-calorie snacks.</li>
<li>Phone charger.</li>
<li>Red cloth for the antenna.</li>
<li>Candle in a tin can, for a little heat and light.</li>
</ul>
<p><b>Go-bag (grab and leave):</b></p>
<ul>
<li>3 days of food and water.</li>
<li>Filter or bleach.</li>
<li>Layers and rain gear.</li>
<li>Fire starters (lighter, ferro rod, tinder).</li>
<li>Knife, cordage, tarp, whistle, headlamp.</li>
<li>First aid kit and meds.</li>
<li>Paper map and compass.</li>
<li>Your MeshCore radio and a power bank.</li>
</ul>`,
  },
  {
    id: 'power', icon: '🔋', title: 'Power & batteries',
    html: `
<ul>
<li><b>Phone:</b> airplane mode with <b>Bluetooth turned back on</b> keeps Meshscout talking to your radio while using far less battery. Also drop the screen brightness, close other apps and keep the phone warm (cold drains batteries fast).</li>
<li><b>Charge from the car</b> only with the engine running, outdoors, with the exhaust clear.</li>
<li><b>MeshCore radio:</b> lower transmit power when the repeaters are close, and send fewer adverts. A T114 or Heltec lasts days on a power bank.</li>
<li><b>Solar:</b> a small folding panel into a power bank, charged midday in full sun, keeps radios and phones going indefinitely.</li>
<li><b>Generator:</b> outside only, at least 20 ft from the house. Plug appliances in with heavy extension cords. Never back-feed the house wiring through an outlet: it can kill line workers.</li>
</ul>`,
  },
];
