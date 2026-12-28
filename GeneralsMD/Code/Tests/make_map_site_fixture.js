// Prints map_site_fixture.inc, what test_map_site's server serves: two lists signed the way the site signs
// them (pure ed25519 over the body, base64) and the files they name.  The key is made here and thrown away,
// so a changed list means running this again:
//   node make_map_site_fixture.js > map_site_fixture.inc
const crypto = require('crypto');
const zlib = require('zlib');

const { publicKey, privateKey } = crypto.generateKeyPairSync('ed25519');
const sha256 = bytes => crypto.createHash('sha256').update(bytes).digest('hex');

// deterministic, and nothing like each other
function bytes(seed, length, noisy) {
  const out = Buffer.alloc(length);
  for (let i = 0, x = seed; i < length; ++i) {
    x = (Math.imul(x, 1103515245) + 12345) >>> 0;
    out[i] = noisy ? x >>> 16 : (i >> 6) + seed;
  }
  return out;
}

const files = [];
function file(address, content, packed) {
  const z = packed ? zlib.deflateSync(content, { level: 9 }) : null;
  files.push([`/api/maps/${address}${z ? '.z' : ''}`, z || content]);
  const name = decodeURIComponent(address.split('/').pop());
  return [name, content.length, sha256(content), ...(z ? [z.length] : [])];
}

const picture = bytes(3, 9000, false);
const first = {
  slug: 'Canyon Fodder', name: 'Canyon Fodder', version: '1', author: 'Reforged', players: 3, size: '320x320',
  description: null, preview: null, reforged: true,
  files: [
    file('Canyon%20Fodder/1/Canyon%20Fodder.map', bytes(1, 20000, false), true),
    file('Canyon%20Fodder/1/Canyon%20Fodder.tga', picture, true),
    file('Canyon%20Fodder/1/map.ini', Buffer.from('; one\r\n'), false),
  ],
};
const second = {
  ...first, version: '2',
  files: [first.files[0], first.files[1], file('Canyon%20Fodder/2/map.ini', Buffer.from('; two, longer\r\n'), false)],
};
const basin = {
  slug: 'Meltdown Basin [10]', name: 'Eriyen Çanak', version: '1.0', author: null, players: 10, size: null,
  description: 'x', preview: 'abc', reforged: true,
  files: [
    file('Meltdown%20Basin%20%5B10%5D/1.0/Meltdown%20Basin%20%5B10%5D.map', bytes(7, 9000, true), false),
    ['page.png', 5, sha256('five!')],		// the site's page shows it, the game does not read it
  ],
};
const old = {
  slug: 'Old Desert', name: 'Old Desert', version: '1', author: 'Someone', players: 2, size: null, description: null, preview: null,
  files: [file('Old%20Desert/1/Old%20Desert.map', Buffer.from('old'), false), file('Old%20Desert/1/Old%20Desert.tga', Buffer.from('pic'), false)],
};
const later = {
  ...old, slug: 'Later', name: 'Later', reforged: true, game: '7.1',
  files: [file('Later/1/Later.map', Buffer.from('later'), false)],
};
const h = sha256('');
const refused = [
  { ...old, slug: '..', files: [['...map', 1, h]] },
  { ...old, slug: 'a/b', files: [['a/b.map', 1, h]] },
  { ...old, slug: 'NUL', files: [['NUL.map', 1, h]] },
  { ...old, slug: 'No Map', files: [['No Map.tga', 1, h]] },
  { ...old, slug: 'Program', files: [['Program.map', 1, h], ['run.exe', 1, h]] },
  { ...old, slug: 'Climber', files: [['Climber.map', 1, h], ['..\\..\\x.ini', 1, h]] },
  { ...old, slug: 'Huge', files: [['Huge.map', 5 * 1024 * 1024 + 1, h]] },
  { ...old, slug: 'Bomb', files: [['Bomb.map', 10, h, 4000000]] },
  { ...old, slug: 'Hashless', files: [['Hashless.map', 1, 'abc']] },
  { ...old, slug: 'Below', files: [['Below.map', -1, h]] },
  { ...old, slug: 'Twice', files: [['Twice.map', 1, h], ['twice.MAP', 1, h]] },
  { ...old, slug: 'canyon FODDER', files: [['canyon FODDER.map', 1, h]] },
  { ...old, slug: 'Unsaid', game: '>=7', files: [['Unsaid.map', 1, h]] },
];

const text = value => JSON.stringify(value).replace(/[^\x20-\x7E]+/g, s => [...Buffer.from(s)].map(b => `\\${b.toString(8).padStart(3, '0')}`).join('')).replace(/\?\?/g, '?\\?');
const list = maps => JSON.stringify({ files: 'https://unused/{slug}/{version}/{path}', preview: 'https://unused', maps });
function print(name, body) {
  console.log(`static const char ${name}[] =`);
  for (let i = 0; i < body.length; i += 96) console.log(`\t${text(body.slice(i, i + 96))}`);
  console.log(';');
  console.log(`static const char ${name}_SIGNATURE[] = "${crypto.sign(null, Buffer.from(body), privateKey).toString('base64')}";\n`);
}

console.log('// made by make_map_site_fixture.js, which threw the signing key away; do not edit\n');
console.log(`static const char SITE_KEY[] = "${Buffer.from(publicKey.export({ format: 'jwk' }).x, 'base64url').toString('base64')}";\n`);
print('FIRST_LIST', list([first, basin, old, later, ...refused]));
print('SECOND_LIST', list([second, basin]));
console.log('static const struct { const char *path; const char *base64; } SITE_FILES[] = {');
for (const [path, content] of files) {
  console.log(`\t{ "${path}",`);
  const b = content.toString('base64');
  for (let i = 0; i < b.length; i += 110) console.log(`\t\t"${b.slice(i, i + 110)}"${i + 110 >= b.length ? ' },' : ''}`);
}
console.log('};');
