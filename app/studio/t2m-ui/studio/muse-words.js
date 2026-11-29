// The prompt muse's phrase library (US-51): what Studio suggests in the "Describe the music" box, with no language
// model. Every style word below is one text2midi's plain keyword reader knows (t2m-session prompt.rs STYLE_WORDS), with
// the style's own tempo range (t2m-core data/styles); keys are written the way that reader takes them ("in E flat
// minor"). No phrase outside STYLES may contain a word the reader treats as a style, a mood, a feel or a key: RESERVED
// (test_studio_muse.py checks the whole library).

// text2midi's reader: style words, feel words (scale the tempo), mood words (pick major / minor), key words.
export const RESERVED = [
  'lofi', 'lo-fi', 'study', 'chillhop', 'trap', 'boombap', 'boom-bap', 'hiphop', 'rap', 'house', 'techno', 'edm',
  'funk', 'funky', 'jazz', 'swing', 'bossa', 'reggae', 'rock', 'cinematic', 'orchestral', 'epic', 'film', 'pop',
  'slow', 'slower', 'relaxed', 'mellow', 'chill', 'calm', 'gentle', 'laid-back',
  'fast', 'faster', 'upbeat', 'energetic', 'driving', 'lively', 'quick',
  'sad', 'dark', 'melancholy', 'melancholic', 'moody', 'minor', 'somber', 'haunting',
  'happy', 'bright', 'joyful', 'joyous', 'major', 'cheerful', 'sunny', 'uplifting', 'bpm', 'flat', 'sharp',
];

// id: text2midi style · words: what may name it (each maps to that style in the reader) · nouns: what to call a piece
// · tempo: the style's range · lean: the mode it leans to · inst / tex: its instruments and production touches
export const STYLES = [
  { id: 'hiphop.lofi', words: ['lofi', 'lo-fi', 'chillhop'], nouns: ['beat', 'loop', 'tape', 'groove'], tempo: [60, 90], lean: 'minor',
    inst: ['dusty Rhodes chords', 'a muted hollow-body guitar', 'soft brushed drums', 'a warm upright bass', 'a sleepy saxophone line',
      'a detuned felt piano', 'mellotron flutes', 'a lazy kick and rimshot', 'a nylon guitar motif', 'a hazy vibraphone', 'a thumb piano riff', 'lazy finger snaps'],
    tex: ['vinyl crackle', 'tape hiss', 'wobbly tape warble', 'a rainy window ambience', 'muffled low-pass filtering', 'dusty sampled chords'] },
  { id: 'hiphop.trap', words: ['trap'], nouns: ['beat', 'banger', 'instrumental', 'anthem'], tempo: [130, 170], lean: 'minor',
    inst: ['rolling hi-hat triplets', 'a booming 808', 'an eerie bell melody', 'a choir pad', 'a plucked koto riff', 'staccato strings',
      'a glassy synth lead', 'snappy claps', 'a flute hook', 'a distorted sub glide', 'a music box melody', 'pitched vocal chops'],
    tex: ['heavy sidechain', 'a wide stereo pad bed', 'gritty saturation', 'a reversed cymbal swell', 'stuttering hat rolls', 'deep sub pressure'] },
  { id: 'hiphop.boombap', words: ['boom-bap', 'boombap', 'hiphop'], nouns: ['beat', 'joint', 'cut', 'groove'], tempo: [80, 100], lean: 'minor',
    inst: ['a chopped soul sample', 'a punchy kick and crisp snare', 'a walking upright bass', 'scratched horn stabs', 'a dusty piano loop',
      'a muted trumpet', 'a vibraphone hook', 'a thick bassline', 'a flute sample', 'organ stabs', 'a string sample', 'a tambourine shuffle'],
    tex: ['SP-1200 grit', 'vinyl dust', 'crunchy drum breaks', 'swung sixteenths', 'a head-nod pocket', 'warm tape compression'] },
  { id: 'electronic.house', words: ['house'], nouns: ['groove', 'track', 'cut', 'tune'], tempo: [120, 130], lean: 'minor',
    inst: ['piano stabs', 'a rolling bassline', 'a four-on-the-floor kick', 'filtered disco chords', 'organ chords', 'shimmering shakers',
      'a soulful vocal chop', 'a plucky synth riff', 'open hi-hats on the offbeat', 'a deep sub bass', 'a string swell', 'conga loops'],
    tex: ['pumping sidechain', 'a filter sweep build', 'lush reverb tails', 'a warm analog glow', 'a crowd-lifting breakdown', 'a crisp clap on two and four'] },
  { id: 'electronic.techno', words: ['techno'], nouns: ['track', 'cut', 'workout', 'loop'], tempo: [120, 150], lean: 'minor',
    inst: ['a pounding kick', 'an acid 303 line', 'metallic percussion', 'a hypnotic synth arpeggio', 'a rumbling sub', 'industrial claps',
      'a modular bleep sequence', 'a droning pad', 'clanging hats', 'a stabbing chord', 'a tom roll', 'a ride cymbal groove'],
    tex: ['warehouse reverb', 'relentless sixteenths', 'a patient filter opening', 'gritty distortion', 'tape delay throws', 'a hypnotic loop that evolves'] },
  { id: 'funk.classic', words: ['funk', 'funky'], nouns: ['groove', 'jam', 'workout', 'number'], tempo: [95, 120], lean: 'minor',
    inst: ['a slap bass line', 'chicken-scratch guitar', 'a tight horn section', 'a clavinet riff', 'a ghost-note snare', 'a talk box hook',
      'a Hammond organ', 'a cowbell groove', 'a wah guitar', 'a syncopated kick', 'a brass stab', 'congas and bongos'],
    tex: ['a deep pocket', 'tight sixteenth hats', 'a call-and-response horn hook', 'a breakdown on the one', 'warm tube saturation', 'a sweaty live-room feel'] },
  { id: 'jazz.swing', words: ['jazz', 'swing'], nouns: ['tune', 'number', 'standard', 'set'], tempo: [110, 200], lean: 'major',
    inst: ['a walking bass', 'brushed snare', 'a muted trumpet solo', 'a tenor saxophone', 'comping piano', 'a clarinet melody',
      'a big band horn section', 'a ride cymbal pulse', 'a hollow-body guitar', 'a trombone smear', 'a vibraphone solo', 'a stride piano left hand'],
    tex: ['a smoky club sound', 'call-and-response horns', 'a shout chorus', 'a loose behind-the-beat feel', 'a room mic warmth', 'trading fours'] },
  { id: 'latin.bossa', words: ['bossa'], nouns: ['nova', 'tune', 'song', 'groove'], tempo: [110, 150], lean: 'major',
    inst: ['a nylon guitar', 'a soft flute melody', 'a brushed shaker', 'a soft upright bass', 'a rim click pattern', 'a Rhodes piano',
      'a muted trumpet', 'a breathy saxophone', 'a cuica accent', 'string pads', 'a vibraphone', 'a light surdo'],
    tex: ['a hushed intimate mix', 'lazy syncopation', 'soft room reverb', 'a breezy feel', 'a wandering melody', 'warm close-miked guitar'] },
  { id: 'reggae.roots', words: ['reggae'], nouns: ['riddim', 'groove', 'tune', 'jam'], tempo: [60, 90], lean: 'major',
    inst: ['an offbeat skank guitar', 'a heavy dub bassline', 'a one-drop drum groove', 'an organ bubble', 'a melodica line', 'horn stabs',
      'a rimshot', 'a nyabinghi drum', 'a spring reverb snare', 'a piano skank', 'a trombone line', 'a shaker'],
    tex: ['dub echo throws', 'spring reverb splashes', 'a deep sub weight', 'a laid-in-the-pocket feel', 'tape delay feedback', 'a sound system bass'] },
  { id: 'rock.classic', words: ['rock'], nouns: ['song', 'anthem', 'tune', 'number'], tempo: [100, 140], lean: 'major',
    inst: ['crunchy power chords', 'a pounding bass', 'a big snare', 'a soaring guitar solo', 'a Hammond organ', 'a piano riff',
      'a twelve-string guitar', 'a cowbell', 'a tom fill', 'a slide guitar', 'a stacked vocal hook', 'a fuzz riff'],
    tex: ['stadium reverb', 'a wall of guitars', 'a garage-band rawness', 'a big singalong chorus', 'tube amp warmth', 'a double-time ending'] },
  { id: 'cinematic.orchestral', words: ['cinematic', 'orchestral', 'epic'], nouns: ['cue', 'score', 'theme', 'piece'], tempo: [60, 120], lean: 'minor',
    inst: ['soaring strings', 'french horns', 'thundering taiko drums', 'a solo cello', 'a choir', 'a celesta melody', 'a harp arpeggio',
      'low brass', 'a piano ostinato', 'a solo violin', 'timpani rolls', 'woodwind flourishes'],
    tex: ['a patient build to a huge climax', 'a hall reverb', 'swelling dynamics', 'a hushed opening', 'a heroic theme', 'a final crescendo'] },
  { id: 'pop.generic', words: ['pop'], nouns: ['song', 'hook', 'tune', 'single'], tempo: [90, 130], lean: 'major',
    inst: ['a catchy synth hook', 'handclaps', 'a sparkling piano', 'a punchy kick', 'a bouncing bass', 'a guitar strum', 'a vocal chop hook',
      'shimmering pads', 'a plucked synth', 'a string line', 'finger snaps', 'a whistled melody'],
    tex: ['a big chorus lift', 'a sparkly top end', 'a pre-chorus build', 'a radio-ready mix', 'a sticky earworm hook', 'tight sidechain'] },
];

// mood: its words, and the mode it suits (any: either)
export const MOODS = [
  ...['sad', 'dark', 'melancholy', 'moody', 'somber', 'haunting', 'brooding', 'wistful', 'bittersweet', 'nocturnal', 'yearning',
    'mysterious', 'stormy', 'lonely', 'tense', 'eerie', 'smoky', 'restless', 'aching', 'shadowy', 'nostalgic', 'introspective'].map((w) => ({ w, mode: 'minor' })),
  ...['happy', 'bright', 'joyful', 'cheerful', 'sunny', 'uplifting', 'playful', 'warm', 'golden', 'hopeful', 'carefree', 'radiant',
    'triumphant', 'tender', 'sweet', 'glowing', 'romantic', 'proud', 'festive', 'sparkling', 'bouncy', 'heartfelt'].map((w) => ({ w, mode: 'major' })),
  ...['dreamy', 'hypnotic', 'cosmic', 'hazy', 'floating', 'mystical', 'groovy', 'soulful', 'gritty', 'raw', 'lush', 'airy',
    'intimate', 'cinematic-feeling', 'retro', 'futuristic', 'organic', 'spacious'].map((w) => ({ w: w === 'cinematic-feeling' ? 'widescreen' : w, mode: 'any' })),
];

// feel: tempo lean (slow: the style's lower third, fast: the upper, mid: the middle)
export const FEELS = [
  ...['slow', 'relaxed', 'mellow', 'calm', 'gentle', 'laid-back', 'unhurried', 'lazy', 'drifting', 'swaying'].map((w) => ({ w, lean: 'slow' })),
  ...['fast', 'upbeat', 'energetic', 'driving', 'lively', 'urgent', 'racing', 'frantic', 'bouncing', 'stomping'].map((w) => ({ w, lean: 'fast' })),
  ...['steady', 'rolling', 'loping', 'strutting', 'swaggering', 'head-nodding', 'shuffling', 'pulsing'].map((w) => ({ w, lean: 'mid' })),
];

// scene parts (combined: time × place × action → tens of thousands of scenes)
export const TIMES = ['at midnight', 'at dawn', 'at golden hour', 'after the rain', 'on a Sunday morning', 'under neon lights',
  'in late autumn', 'on a snowy evening', 'at 3 a.m.', 'on the first warm day of spring', 'during a thunderstorm', 'at sunset',
  'on a foggy morning', 'in the dead of winter', 'on a humid summer night', 'just before sunrise', 'under a full moon',
  'on a lazy afternoon', 'at the end of the world', 'on New Year\'s Eve', 'in the blue hour', 'on a rainy Tuesday',
  'at the stroke of midnight on a rooftop', 'during the monsoon', 'in the last week of summer', 'on the longest night of the year', 'at high tide', 'during a power cut', 'on the first snow', 'as the festival lights come on', 'at the end of a long shift', 'on a hazy August evening', 'under the northern lights', 'in a heatwave', 'on a cold clear night', 'at the last call'];
export const PLACES = ['a quiet Tokyo alley', 'a seaside town', 'an empty train platform', 'a rooftop garden', 'a desert highway',
  'a candlelit kitchen', 'a forest cabin', 'a busy night market', 'a lonely lighthouse', 'a basement club', 'a neon arcade',
  'a mountain pass', 'a sleepy fishing village', 'a space station', 'a moonlit beach', 'a crowded subway car', 'an old library',
  'a Havana street corner', 'a roller rink', 'a castle courtyard', 'a ferry deck', 'a pine forest', 'a city skyline',
  'a laundromat', 'a vineyard', 'a frozen lake', 'a carnival', 'a recording booth', 'a jungle temple', 'a Paris cafe',
  'a Marrakesh riad', 'a Mumbai local train', 'a Lagos danfo bus', 'a Seoul night street', 'a Hong Kong ferry', 'a Berlin U-Bahn platform', 'a Reykjavik harbour', 'a Kyoto teahouse', 'a Havana rooftop', 'a Cape Town beach road', 'a Bangkok night market', 'a Lisbon miradouro', 'a Saharan oasis', 'a Patagonian glacier', 'a Nairobi rooftop', 'a Montreal snow street', 'a Venice canal', 'a Siberian train', 'a Scottish island', 'an Amazon riverboat', 'a Cairo felucca', 'a Mexico City lucha arena', 'a drive-in cinema', 'an abandoned mall', 'a greenhouse full of orchids', 'an observatory dome', 'a sleeper train', 'a tiny cellar bar', 'a lantern festival', 'a skate park at dusk', 'a hilltop monastery', "a lighthouse keeper's cottage"];
export const ACTIONS = ['walking home', 'waiting for a call that never comes', 'cruising with the windows down', 'watching the city lights',
  'dancing alone', 'reading old letters', 'chasing the last bus', 'falling in love again', 'leaving town for good', 'cooking for friends',
  'floating through zero gravity', 'running through the rain', 'sharing headphones on a long ride', 'staring at the ceiling',
  'getting ready for a big night', 'saying goodbye at the station', 'riding a bike downhill', 'stargazing on the roof',
  'sneaking out after curfew', 'sailing past the harbour lights', 'writing a letter you won\'t send', 'coming home after years away',
  'learning to dance in the kitchen', 'packing up a childhood bedroom', 'racing the sunrise on a motorbike', 'meeting an old friend by chance', 'watching fireworks from a hill', 'losing track of time', 'walking a dog through empty streets', 'drifting on a lake in a rowboat', 'planting a garden', 'waiting out the storm', 'dreaming of a city you have never seen', 'fixing an old car', 'hiking above the clouds', "dancing at a cousin's wedding", 'burning a playlist for someone', 'taking the long way home', 'counting down to midnight', 'flying a kite on the beach', 'finding a box of old photographs', 'watching trains go by'];

// arrangement ideas (the reader skips them; a language model, when set up, takes them as the shape of the piece)
export const ARRANGE = ['with a long atmospheric intro', 'that builds to a big finish', 'with a breakdown in the middle',
  'ending on a soft fade', 'with call-and-response melodies', 'built around a hook you can hum', 'with a key change near the end',
  'that strips back to one instrument before the last chorus', 'with a surprise half-time section', 'with a counter-melody in the second half',
  'opening with just drums', 'with a melody that keeps climbing', 'with lots of space between the notes', 'with a tight two-bar riff',
  'with a dramatic pause before the final section', 'where the bass carries the melody', 'with a drum solo break', 'that starts sparse and ends lush', 'with a hook that returns in a new key', 'with interlocking melodies', 'with a delicate music box ending', 'built on a repeating four-chord loop', 'with a bridge that changes the mood', 'with an unexpected stop-time section'];

// themes: words a person might type → what goes with them (moods, styles, scenes): the muse's associations
export const THEMES = [
  { on: ['rain', 'rainy', 'storm', 'drizzle', 'umbrella', 'puddle'], moods: ['wistful', 'introspective', 'nostalgic'], styles: ['hiphop.lofi', 'latin.bossa', 'jazz.swing'],
    scenes: ['after the rain', 'during a thunderstorm', 'on a rainy Tuesday', 'running through the rain'] },
  { on: ['night', 'midnight', 'late', 'moon', 'stars', 'nocturnal'], moods: ['nocturnal', 'mysterious', 'dreamy'], styles: ['hiphop.lofi', 'electronic.techno', 'jazz.swing'],
    scenes: ['at midnight', 'at 3 a.m.', 'under a full moon', 'stargazing on the roof'] },
  { on: ['ocean', 'sea', 'beach', 'waves', 'surf', 'coast', 'island', 'tropical'], moods: ['carefree', 'sweet', 'airy'], styles: ['latin.bossa', 'reggae.roots', 'electronic.house'],
    scenes: ['a moonlit beach', 'a seaside town', 'sailing past the harbour lights', 'a ferry deck'] },
  { on: ['love', 'romance', 'romantic', 'crush', 'heart', 'kiss', 'date'], moods: ['romantic', 'tender', 'heartfelt'], styles: ['latin.bossa', 'pop.generic', 'funk.classic'],
    scenes: ['falling in love again', 'a candlelit kitchen', 'sharing headphones on a long ride', 'a Paris cafe'] },
  { on: ['space', 'cosmic', 'galaxy', 'planet', 'astronaut', 'orbit', 'alien'], moods: ['cosmic', 'futuristic', 'spacious'], styles: ['electronic.techno', 'cinematic.orchestral', 'hiphop.trap'],
    scenes: ['a space station', 'floating through zero gravity', 'under a full moon'] },
  { on: ['city', 'urban', 'street', 'downtown', 'neon', 'subway', 'traffic'], moods: ['restless', 'gritty', 'nocturnal'], styles: ['hiphop.boombap', 'hiphop.trap', 'electronic.house'],
    scenes: ['under neon lights', 'a crowded subway car', 'watching the city lights', 'a city skyline'] },
  { on: ['forest', 'woods', 'nature', 'trees', 'mountain', 'river', 'wild'], moods: ['organic', 'mystical', 'tender'], styles: ['cinematic.orchestral', 'latin.bossa', 'hiphop.lofi'],
    scenes: ['a forest cabin', 'a pine forest', 'a mountain pass', 'on a foggy morning'] },
  { on: ['party', 'dance', 'club', 'celebrate', 'weekend', 'friday', 'disco'], moods: ['festive', 'bouncy', 'groovy'], styles: ['electronic.house', 'funk.classic', 'pop.generic'],
    scenes: ['getting ready for a big night', 'a basement club', 'a roller rink', 'on New Year\'s Eve'] },
  { on: ['summer', 'sun', 'heat', 'vacation', 'holiday', 'pool'], moods: ['sunny', 'carefree', 'golden'], styles: ['reggae.roots', 'pop.generic', 'latin.bossa'],
    scenes: ['on a humid summer night', 'at golden hour', 'cruising with the windows down', 'on a lazy afternoon'] },
  { on: ['winter', 'snow', 'cold', 'frost', 'ice', 'christmas'], moods: ['tender', 'wistful', 'glowing'], styles: ['cinematic.orchestral', 'jazz.swing', 'hiphop.lofi'],
    scenes: ['on a snowy evening', 'in the dead of winter', 'a frozen lake'] },
  { on: ['sleep', 'dream', 'lullaby', 'bed', 'tired', 'rest'], moods: ['dreamy', 'hazy', 'tender'], styles: ['hiphop.lofi', 'cinematic.orchestral', 'latin.bossa'],
    scenes: ['staring at the ceiling', 'just before sunrise', 'in the blue hour'] },
  { on: ['coffee', 'cafe', 'morning', 'breakfast', 'work', 'focus'], moods: ['warm', 'intimate', 'hopeful'], styles: ['hiphop.lofi', 'latin.bossa', 'jazz.swing'],
    scenes: ['on a Sunday morning', 'a Paris cafe', 'an old library', 'on a lazy afternoon'] },
  { on: ['road', 'drive', 'car', 'highway', 'trip', 'travel', 'journey'], moods: ['restless', 'hopeful', 'nostalgic'], styles: ['rock.classic', 'electronic.house', 'funk.classic'],
    scenes: ['a desert highway', 'cruising with the windows down', 'leaving town for good', 'coming home after years away'] },
  { on: ['battle', 'hero', 'war', 'fight', 'victory', 'adventure', 'quest'], moods: ['triumphant', 'tense', 'proud'], styles: ['cinematic.orchestral', 'rock.classic', 'hiphop.trap'],
    scenes: ['a castle courtyard', 'a jungle temple', 'at the end of the world'] },
  { on: ['heartbreak', 'breakup', 'lonely', 'alone', 'miss', 'goodbye', 'tears'], moods: ['aching', 'lonely', 'bittersweet'], styles: ['hiphop.lofi', 'pop.generic', 'cinematic.orchestral'],
    scenes: ['saying goodbye at the station', 'writing a letter you won\'t send', 'waiting for a call that never comes'] },
  { on: ['retro', 'vintage', 'old', 'arcade', '80s', '70s', 'classic'], moods: ['retro', 'nostalgic', 'groovy'], styles: ['funk.classic', 'electronic.house', 'rock.classic'],
    scenes: ['a neon arcade', 'a roller rink', 'reading old letters'] },
];

// keys the way the reader takes them ("in E flat minor"): a capital letter, then flat / sharp spelled out
export const TONICS = ['C', 'C sharp', 'D flat', 'D', 'E flat', 'E', 'F', 'F sharp', 'G', 'A flat', 'A', 'B flat', 'B'];
