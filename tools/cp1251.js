// UTF-8 text -> CP1251 bytes for the characters the translation is allowed to use.
const { CP1251 } = require('./build-fonts');

function encode(text) {
  const out = [];
  for (const ch of text) {
    const code = ch.codePointAt(0);
    if (code < 0x80) out.push(code);
    else if (CP1251.has(ch)) out.push(CP1251.get(ch));
    else throw new Error(`character not representable: ${JSON.stringify(ch)} U+${code.toString(16)}`);
  }
  return Buffer.from(out);
}

module.exports = { encode };
