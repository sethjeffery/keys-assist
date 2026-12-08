const tones = ['C', 'C♯', 'D', 'E♭', 'E', 'F', 'F♯', 'G', 'A♭', 'A', 'B♭', 'B'];
const demos = { playback: true, generative: true, arranger: true };
const elapsed = { playback: 0, generative: 0, arranger: 0 };
const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
let paused = reducedMotion.matches;
let playbackKey = 0;
let level = .66;
let nextLevel = 0;
const voices = [
  { offsets: [0, 2, 4], step: 0, nextNote: 1.3, nextParticle: 0 },
  { offsets: [7, 9, 5], step: 0, nextNote: 2.2, nextParticle: .08 },
  { offsets: [12, 16, 14], step: 0, nextNote: 3.3, nextParticle: .14 }
];
let root = 7;
let scene = 0;

function makeToneButtons(id, initial, select) {
  const group = document.getElementById(id);
  return tones.map((tone, index) => {
    const button = document.createElement('button');
    button.type = 'button';
    button.textContent = tone;
    if (tone.length > 1) button.classList.add('accidental');
    button.setAttribute('aria-pressed', index === initial);
    button.addEventListener('click', () => {
      group.querySelector('[aria-pressed="true"]').setAttribute('aria-pressed', 'false');
      button.setAttribute('aria-pressed', 'true');
      select(index);
      render();
    });
    group.append(button);
    return button;
  });
}

const trackLevels = tones.map((_, index) => index === 0 ? 0.66 : 0);
const filename = document.querySelector('#filename');
const playbackButtons = makeToneButtons('playback-tones', playbackKey, index => {
  playbackKey = index;
  filename.textContent = `Sea of Glass · ${tones[index]}.wav`;
});
makeToneButtons('root-tones', root, index => {
  root = index;
  elapsed.generative = 0;
  voices.forEach((voice, index) => {
    voice.step = 0;
    voice.nextNote = 1.3 + index;
    voice.nextParticle = index * .07;
  });
});

const keyboard = document.querySelector('#keys');
let whiteCount = 0;
const keys = Array.from({ length: 36 }, (_, index) => {
  const pitch = index % 12;
  const key = document.createElement('div');
  const sharp = [1, 3, 6, 8, 10].includes(pitch);
  key.className = sharp ? 'piano-key sharp' : 'piano-key';
  if (sharp) {
    key.style.setProperty('--left', `${whiteCount / 21 * 100 - 1.325}%`);
  } else {
    whiteCount++;
  }
  if (pitch === 0) {
    const label = document.createElement('small');
    label.textContent = `C${3 + index / 12}`;
    key.append(label);
  }
  keyboard.append(key);
  return key;
});

function emitParticle(key) {
  const dot = document.createElement('i');
  dot.className = 'particle';
  dot.style.setProperty('--x', `${20 + Math.random() * 60}%`);
  dot.style.setProperty('--life', `${.65 + Math.random() * .65}s`);
  dot.style.setProperty('--drift', `${Math.random() * 16 - 8}px`);
  dot.addEventListener('animationend', () => dot.remove(), { once: true });
  key.append(dot);
}

const arrangements = [
  [[0, 12, 9], [25, 19, 9], [50, 36, 4]],
  [[0, 18, 7], [25, 20, 5], [50, 23, 4], [76, 19, 2]],
  [[0, 45, 9], [0, 45, 5], [49, 46, 4], [66, 28, 0]]
];
const roll = document.querySelector('#roll');
const playhead = roll.querySelector('.playhead');
const noteLabels = document.querySelector('#note-labels');
['A4', 'A♭4', 'G4', 'G♭4', 'F4', 'E4', 'E♭4', 'D4', 'D♭4', 'C4', 'B3', 'B♭3'].forEach(label => {
  const note = document.createElement('span');
  note.textContent = label;
  note.classList.toggle('accidental', label.includes('♭'));
  noteLabels.append(note);
});
let notes = [];

function loadArrangement(index) {
  scene = index;
  elapsed.arranger = 0;
  roll.replaceChildren(playhead);
  notes = arrangements[index].map(([start, length, pitch]) => {
    const note = document.createElement('i');
    note.className = 'midi-note';
    note.style.setProperty('--at', `${start}%`);
    note.style.setProperty('--length', `${length}%`);
    note.style.setProperty('--row', pitch);
    roll.append(note);
    return note;
  });
  render();
}

const sceneButtons = [...document.querySelectorAll('.scenes button')];
sceneButtons.forEach((button, index) => button.addEventListener('click', () => {
  sceneButtons[scene].setAttribute('aria-pressed', 'false');
  button.setAttribute('aria-pressed', 'true');
  document.querySelector('#arrangement').textContent = button.textContent;
  loadArrangement(index);
}));

const motion = document.querySelector('#motion');
function setPaused(value) {
  paused = value;
  document.documentElement.classList.toggle('motion-paused', paused);
  motion.setAttribute('aria-pressed', paused);
  motion.textContent = paused ? 'Resume motion' : 'Pause motion';
}
motion.addEventListener('click', () => setPaused(!paused));
reducedMotion.addEventListener('change', event => setPaused(event.matches));
setPaused(paused);

document.querySelectorAll('[data-transport]').forEach(button => {
  const demo = button.dataset.transport;
  button.addEventListener('click', () => {
    const running = demos[demo] = !demos[demo];
    button.setAttribute('aria-pressed', running);
    button.setAttribute('aria-label', `${running ? 'Stop' : 'Start'} ${demo} demo`);
    button.textContent = running ? '■' : '▶';
    render();
  });
});

function render(delta = 0) {
  if (delta && elapsed.playback >= nextLevel) {
    level = .52 + Math.random() * .26;
    nextLevel = elapsed.playback + .08 + Math.random() * .48;
  }
  playbackButtons.forEach((button, index) => {
    const target = demos.playback && index === playbackKey ? level : 0;
    trackLevels[index] += (target - trackLevels[index]) * (paused ? 1 : Math.min(1, delta * 5));
    button.style.setProperty('--level', trackLevels[index].toFixed(3));
  });

  const scale = [0, 2, 4, 5, 7, 9, 11];
  const rootKey = root + (root < 7 ? 12 : 0);
  const now = elapsed.generative;
  const activeKeys = demos.generative ? voices.map(voice => {
    if (now >= voice.nextNote) {
      voice.step = (voice.step + 1) % voice.offsets.length;
      voice.nextNote = now + 1.1 + Math.random() * 2.6;
    }
    const index = rootKey + voice.offsets[voice.step];
    if (delta && now >= voice.nextParticle) {
      emitParticle(keys[index]);
      voice.nextParticle = now + .15 + Math.random() * .18;
    }
    return index;
  }) : [];
  keys.forEach((key, index) => {
    key.classList.toggle('in-scale', scale.includes((index - root + 12) % 12));
    key.classList.toggle('active', activeKeys.includes(index));
  });

  const progress = (elapsed.arranger * 25) % 100;
  playhead.style.left = `${progress}%`;
  notes.forEach((note, index) => {
    const [start, duration] = arrangements[scene][index];
    note.classList.toggle('active', demos.arranger && progress >= start && progress < start + duration);
  });
}

loadArrangement(0);
let lastFrame = performance.now();
setInterval(() => {
  const now = performance.now();
  const delta = Math.min(.1, (now - lastFrame) / 1000);
  lastFrame = now;
  if (paused || document.hidden) return;
  for (const demo of Object.keys(demos)) {
    if (demos[demo]) elapsed[demo] += delta;
  }
  render(delta);
}, 50);
