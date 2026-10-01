// flasher-lock.js - the access-code screen of the flasher page.

const glyphCorrectHash = "098dc4ef60d43ae2c7fd7a5ca7658e6223a7528df221435733e6978492ae1409"; 

if(localStorage.getItem('glyph_unlocked') === 'true') {
    document.getElementById('glyph-security-overlay').style.display = 'none';
}

async function unlockGlyph() {
    const pass = document.getElementById('glyph-pass-input').value;
    const msg = document.getElementById('glyph-error-msg');

    const encoder = new TextEncoder();
    const data = encoder.encode(pass);
    const hashBuffer = await crypto.subtle.digest('SHA-256', data);
    const hashArray = Array.from(new Uint8Array(hashBuffer));
    const inputHash = hashArray.map(b => b.toString(16).padStart(2, '0')).join('');

    if (inputHash === glyphCorrectHash) {
        document.getElementById('glyph-security-overlay').style.display = 'none';
        localStorage.setItem('glyph_unlocked', 'true');
    } else {
        msg.style.display = 'block';
    }
}

document.getElementById('glyph-pass-input').addEventListener('keypress', function(e) {
    if(e.key === 'Enter') unlockGlyph();
});
