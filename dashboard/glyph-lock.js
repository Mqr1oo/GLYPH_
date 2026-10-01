// glyph-lock.js - the access-code screen. Loaded at the top of <body>, right
// after the overlay it controls, so the app never shows before the check.

// ------------------------------------------------------------------
// CODUL DE ACCES
//
// Un singur cod, pe care il alegi tu si il dai cui vrei - la fel ca inainte.
// Ce s-a schimbat e doar felul in care e stocat aici:
//
//   inainte: SHA-256(cod), fara salt
//            SHA-256 e proiectat sa fie rapid, deci un GPU incearca
//            miliarde de variante pe secunda; un cod scurt cade in secunde.
//
//   acum:    PBKDF2-HMAC-SHA256(cod, salt aleator, 300.000 de iteratii)
//            fiecare incercare costa ~0.3 s, deci un atac prin dictionar
//            devine nepractic. Saltul face inutile tabelele precalculate.
//
// Ca sa schimbi codul: deschide set-lock-code.html, scrie codul, si
// inlocuieste cele trei valori de mai jos cu ce iti afiseaza.
//
// Limita reala, ca sa fie clar: verificarea ruleaza in browserul
// vizitatorului. Tine departe pe cineva care nimereste linkul, nu pe cineva
// care deschide DevTools. Daca vrei sa fie de netrecut, trebuie verificat pe
// server - GitHub Pages nu poate, dar Cloudflare Access sau un Worker mic
// in fata paginii pot.
// ------------------------------------------------------------------
const GLYPH_LOCK = {
    salt: "07f7933ba770d61c5a8983937e789216",          // <-- din set-lock-code.html
    hash: "d80f777086b492e7b1e34ae8452b621f8e06bdf11a34ecb22a9f29f574054950",          // <-- din set-lock-code.html
    iterations: 300000
};

(function () {
    const UNLOCK_KEY = 'glyph_unlocked_v2';

    const overlay  = document.getElementById('glyph-security-overlay');
    const input    = document.getElementById('glyph-pass-input');
    const showBox  = document.getElementById('glyph-show-code');
    const button   = document.getElementById('glyph-unlock-btn');
    const errorMsg = document.getElementById('glyph-error-msg');
    const subtitle = document.getElementById('glyph-lock-sub');

    const configured = GLYPH_LOCK.salt.length > 0 && GLYPH_LOCK.hash.length > 0;

    // Inside the GLYPH app from the store there is no casual visitor to keep
    // out: whoever installed it owns the device. The gate is for the website.
    if (window.GlyphNative && window.GlyphNative.isApp) {
        overlay.style.display = 'none';
        return;
    }

    function fail(text) {
        errorMsg.textContent = text;
        errorMsg.style.display = 'block';
    }

    // Fara cod configurat NU se intra. Un gate care se deschide singur
    // cand nu e configurat nu e un gate.
    if (!configured) {
        subtitle.textContent = 'Lock not configured';
        input.style.display = 'none';
        showBox.parentElement.style.display = 'none';
        button.disabled = true;
        button.style.opacity = '0.4';
        button.style.cursor = 'not-allowed';
        fail('Open set-lock-code.html, choose a code, and paste the values into GLYPH_LOCK.');
        return;
    }

    // Deblocarea salvata retine hash-ul curent: daca schimbi codul de acces,
    // toate telefoanele deblocate anterior il cer din nou.
    try {
        if (localStorage.getItem(UNLOCK_KEY) === GLYPH_LOCK.hash) {
            overlay.style.display = 'none';
        }
    } catch (e) { /* localStorage blocat: se cere codul, ceea ce e in regula */ }

    showBox.addEventListener('change', () => {
        input.type = showBox.checked ? 'text' : 'password';
        input.focus();
    });

    function toHex(buf) {
        return Array.from(new Uint8Array(buf))
            .map(b => b.toString(16).padStart(2, '0')).join('');
    }

    async function derive(code, saltHex, iterations) {
        const enc = new TextEncoder();
        const salt = Uint8Array.from(saltHex.match(/../g).map(h => parseInt(h, 16)));
        const key = await crypto.subtle.importKey(
            'raw', enc.encode(code), 'PBKDF2', false, ['deriveBits']);
        const bits = await crypto.subtle.deriveBits(
            { name: 'PBKDF2', salt, iterations, hash: 'SHA-256' }, key, 256);
        return toHex(bits);
    }

    // Comparatie in timp constant: una obisnuita se opreste la primul
    // caracter diferit si scurge informatie prin durata ei.
    function constantTimeEquals(a, b) {
        if (a.length !== b.length) return false;
        let diff = 0;
        for (let i = 0; i < a.length; i++) diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
        return diff === 0;
    }

    async function submit() {
        const code = input.value;
        errorMsg.style.display = 'none';
        if (!code) return;

        button.disabled = true;
        button.textContent = 'CHECKING...';

        try {
            const hash = await derive(code, GLYPH_LOCK.salt, GLYPH_LOCK.iterations);
            if (constantTimeEquals(hash, GLYPH_LOCK.hash)) {
                try { localStorage.setItem(UNLOCK_KEY, GLYPH_LOCK.hash); } catch (e) {}
                overlay.style.display = 'none';
            } else {
                fail('Wrong code.');
                input.value = '';
                input.focus();
            }
        } catch (e) {
            fail('Could not check the code in this browser.');
        } finally {
            button.disabled = false;
            button.textContent = 'UNLOCK';
        }
    }

    button.addEventListener('click', submit);
    input.addEventListener('keypress', e => { if (e.key === 'Enter') submit(); });
})();
