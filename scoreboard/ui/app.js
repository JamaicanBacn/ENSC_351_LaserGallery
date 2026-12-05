'use strict';

const $ = id => document.getElementById(id);
const developer = $('developer');
const actions = ['again', 'home'];
const soundNames = ['Game music', 'Celebration', 'Jar hit', 'Mummy hit', 'Jar spawn', 'Mummy spawn'];
const targetNames = ['Left Jar', 'Left Mummy', 'Middle Jar', 'Coffin', 'Right Jar', 'Right Mummy'];
let roundBusy = false;
let transitionPending = false;
const stageLabels = {
    preparing: () => 'Preparing the gallery…',
    activating: target => `Preparing target ${target}…`,
    active: target => `Target ${target} is active`,
    settling: target => `Target ${target} is finishing`,
    gap: () => `Get ready for the next target`,
    finishing: () => 'Finishing the game…'
};

let selectedGame = 1;
let pending = false;
let shuttingDown = false;
let phase;
let volume;
let volumeTimer;
let received = false;
let lastHits;
let requestRevision = 0;

function renderTargetResults(hits) {
    const next = hits.join(',');
    if (next === lastHits) return;
    lastHits = next;
    $('hit-summary').textContent = `${hits.reduce((total, hit) => total + hit, 0)} total hits`;
    $('target-results').replaceChildren(...hits.map((hit, index) => {
        const card = document.createElement('div');
        card.className = 'target-card';
        const symbol = document.createElement('span');
        symbol.className = 'target-symbol';
        symbol.setAttribute('aria-hidden', 'true');
        symbol.textContent = [0, 2, 4].includes(index) ? '𓇋' : '𓀀';
        const count = document.createElement('strong');
        count.textContent = `× ${hit}`;
        const label = document.createElement('small');
        label.textContent = targetNames[index];
        card.append(symbol, count, label);
        return card;
    }));
}

function render(state) {
    const previousPhase = phase;
    phase = state.phase;
    roundBusy = state.round_busy;
    transitionPending = !!state.transition_pending;
    $('results-wait').hidden = !transitionPending;
    for (const name of ['ready', 'playing', 'finished']) {
        $(name).hidden = name !== phase;
    }

    const p1 = state.player1.padStart(4, '0');
    const p2 = state.player2.padStart(4, '0');
    if ($('score-one').textContent !== p1) $('score-one').textContent = $('final-one').textContent = p1;
    if ($('score-two').textContent !== p2) $('score-two').textContent = $('final-two').textContent = p2;
    renderTargetResults(state.target_hits);

    const roundSeconds = Math.ceil((state.round_remaining_ms || 0) / 1000);
    $('round-time').textContent = state.round_deadline_ns ? `${Math.floor(roundSeconds / 60)}:${String(roundSeconds % 60).padStart(2, '0')}` : '1:00';
    $('combo-display').hidden = state.mode !== 2;
    if (state.mode === 2) {
        const streak = state.streak || 0;
        $('combo-display').textContent = `STREAK ${streak} · NEXT HIT ${Math.min(streak + 1, 5) * 10} PTS`;
    }
    const timed = state.window_ms > 0 && !state.ending;
    const seconds = Math.ceil(state.remaining_ms / 1000);
    $('time').textContent = timed ? `0:${String(seconds).padStart(2, '0')}` : '–';
    $('timer-label').textContent = state.stage === 'gap' ? 'NEXT TARGET' : 'TIME';
    $('time-fill').style.width = timed ? `${100 * state.remaining_ms / state.window_ms}%` : '0%';
    const track = document.querySelector('.time-track');
    track.setAttribute('aria-valuemax', Math.ceil(state.window_ms / 1000));
    track.setAttribute('aria-valuenow', timed ? seconds : 0);
    $('game-hint').textContent = state.ending ? 'Ending game…' : stageLabels[state.stage](state.target);
    $('playing').classList.toggle('urgent', timed && state.stage === 'active' && seconds <= 2);
    $('end-game').disabled = pending || phase !== 'playing' || state.ending;
    $('ir-debug').textContent = [
        state.ending ? 'Ending game…' : stageLabels[state.stage](state.target),
        state.volume < 0 ? '' : `ALSA volume: ${state.volume}%`
    ].filter(Boolean).join('\n');

    if (state.volume >= 0 && volume >= 0 && volume !== state.volume) {
        $('volume-value').textContent = `${state.volume}%`;
        $('volume-fill').style.width = `${state.volume}%`;
        $('volume-overlay').hidden = false;
        clearTimeout(volumeTimer);
        volumeTimer = setTimeout(() => { $('volume-overlay').hidden = true; }, 2500);
    }
    volume = state.volume;

    if (previousPhase && previousPhase !== phase && !developer.open) {
        const focus = {ready: document.querySelector('.game-option'), playing: $('time'), finished: $('again')};
        focus[phase].focus({preventScroll: true});
    }
    $('error').textContent = state.error;
    $('error').hidden = !state.error;
    // Re-enable the results buttons as soon as cleanup releases the round.
    enableActions();
}

async function request(path, method = 'GET', body = null) {
    const revision = ++requestRevision;
    const response = await fetch(path, {method, cache: 'no-store', signal: AbortSignal.timeout(3000), ...(body ? {headers: {'Content-Type': 'application/json'}, body: JSON.stringify(body)} : {})});
    if (!response.ok) throw new Error(`Game server returned ${response.status}`);
    const state = await response.json();
    if (revision === requestRevision) {
        received = true;
        render(state);
        $('connection').textContent = 'GAME SERVER ONLINE';
    }
    return state;
}

function disconnected() {
    received = false;
    $('connection').textContent = 'GAME SERVER OFFLINE';
    $('error').textContent = 'Connection lost. Reconnecting to the game…';
    $('error').hidden = false;
    $('end-game').disabled = true;
}

function enableActions() {
    for (const id of actions) $(id).disabled = pending || !received || transitionPending;
    document.querySelectorAll('.game-option').forEach(button => { button.disabled = pending || !received || roundBusy; });
}

async function action(name) {
    if (pending || !received) return;
    pending = true;
    enableActions();
    $('end-game').disabled = true;
    try {
        const state = await request(`/api/${name}`, 'POST', name === 'start' ? {mode: selectedGame} : null);
        if (name === 'end') developer.close();
        $('end-game').disabled = state.phase !== 'playing' || state.ending;
    } catch {
        disconnected();
    } finally {
        pending = false;
        enableActions();
    }
}

document.querySelectorAll('.game-option').forEach(button => {
    button.onclick = () => {
        selectedGame = Number(button.dataset.game);
        document.querySelectorAll('.game-option').forEach(option => {
            const selected = option === button;
            option.classList.toggle('selected', selected);
            option.setAttribute('aria-pressed', String(selected));
        });
        action('start');
    };
});


let soundVolumes = [100, 100, 100, 100, 100, 100];
let saveTimer;
function drawSoundControls() {
    $('sound-controls').replaceChildren(...soundNames.map((name, i) => {
        const row = document.createElement('label');
        row.className = 'sound-row';
        const label = document.createElement('span'); label.textContent = name;
        const slider = document.createElement('input');
        slider.type = 'range'; slider.min = 0; slider.max = 100; slider.value = soundVolumes[i];
        slider.setAttribute('aria-label', `${name} volume`);
        const value = document.createElement('output'); value.textContent = `${soundVolumes[i]}%`;
        slider.oninput = () => {
            soundVolumes[i] = Number(slider.value); value.textContent = `${slider.value}%`;
            clearTimeout(saveTimer);
            saveTimer = setTimeout(saveSoundVolumes, 150);
        };
        row.append(label, slider, value); return row;
    }));
}
async function saveSoundVolumes() {
    try {
        const response = await fetch('/api/sound-volumes', {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(soundVolumes)});
        if (!response.ok) throw new Error();
        $('sound-status').textContent = 'Saved';
    } catch { $('sound-status').textContent = 'Could not save sound levels'; }
}
async function loadSoundVolumes() {
    try {
        const response = await fetch('/api/sound-volumes', {cache: 'no-store'});
        if (!response.ok) throw new Error();
        soundVolumes = await response.json(); drawSoundControls();
        $('sound-status').textContent = '';
    } catch { $('sound-status').textContent = 'Could not load sound levels'; }
}

$('settings').onclick = () => { developer.showModal(); loadSoundVolumes(); };
$('close-developer').onclick = () => developer.close();
$('again').onclick = () => action('start');
$('home').onclick = () => action('reset');
$('end-game').onclick = () => action('end');
$('exit-program').onclick = async () => {
    if (pending || shuttingDown) return;
    pending = true;
    $('exit-program').disabled = true;
    $('end-game').disabled = true;
    enableActions();
    try {
        const response = await fetch('/api/exit', {method: 'POST', cache: 'no-store'});
        if (!response.ok) throw new Error('Could not exit');
        shuttingDown = true;
        $('connection').textContent = 'GAME SHUTTING DOWN';
        $('ir-debug').textContent = 'Closing the game and screen…';
    } catch {
        pending = false;
        $('exit-program').disabled = false;
        disconnected();
    }
};

let polling = false;
async function poll() {
    if (shuttingDown || pending || polling) return;
    polling = true;
    try {
        await request('/api/state');
    } catch {
        disconnected();
    } finally {
        polling = false;
        enableActions();
    }
}

enableActions();
poll();
setInterval(poll, 200);
