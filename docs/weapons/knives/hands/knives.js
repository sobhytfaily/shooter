const C = require('./core.js'), { fs } = C;
const DIR = process.env.KNIVES || __dirname + '/../../../../Saved/Knives/meshes/', CACHE = __dirname + '/../../../../Saved/Knives/cache/'; fs.mkdirSync(CACHE, { recursive: true });
const SHAPES = {
	field: { pieces: [['Body', [0, 0, 0]]] }, bayonet: { pieces: [['Body', [0, 0, 0]]] }, karambit: { pieces: [['Body', [0, 0, 0]]], reverse: true },
	butterfly: { pieces: [['HandleA', [0, 6.1, .74]], ['Blade', [0, 6.1, .74], 0, 0], ['HandleB', [0, 6.1, -.74], 1, 1]] },
	kukri: { pieces: [['Body', [0, 0, 0]]] }, stiletto: { pieces: [['Body', [0, 0, 0]], ['Blade', [0, 5.35, 0], 0, 0]] }, tanto: { pieces: [['Body', [0, 0, 0]]] }, dagger: { pieces: [['Body', [0, 0, 0]]] } };
function load(name) {
	const S = SHAPES[name], big = name[0].toUpperCase() + name.slice(1);
	return { name, reverse: !!S.reverse, pieces: S.pieces.map(([piece, pivot, joint = -1, on = -1]) => {
		const G = C.readMesh(`${DIR}SM_Knife_${big}_${piece}.mesh`), off = piece === 'Blade' && S.pieces.length > 2 ? [0, 0, 0] : pivot; G.P = G.P.map(p => C.add(p, off));   // all in the knife's own axes
		return { piece, pivot, joint, on, G, F: C.field(G, .15, 3.2, `${CACHE}${name}_${piece}.sdf`) }; }) };
}
module.exports = { SHAPES, load };
