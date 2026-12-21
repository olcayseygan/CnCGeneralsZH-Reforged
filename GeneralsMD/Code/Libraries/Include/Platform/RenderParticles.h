// Native sorted-billboard policy. Backend identity and user options remain separate.
#pragma once
namespace RenderParticles {
// What a sorted billboard's second v carries, and so the program that reads it (ffshader.h, FIRE_LOOK_*).
enum CardLook : unsigned {
	CARD_PLAIN,
	CARD_FIRE,		// the particle's age and a seed
	CARD_FLIPBOOK	// the frame it turns into and how far it has turned
};
void AllowEnhancements(bool allowed); // Classic keeps the original hard/plain picture
void SetSoftParticles(bool enabled);
void SetCardLook(CardLook look);
void TakeSceneDepth(); // only a real billboard batch authorizes the phase-owned depth
}
#if !defined(_WIN32)
struct IDirect3DDevice9;
namespace RenderParticles {
void AllowEnhancements(IDirect3DDevice9 *, bool);
void SetSoftParticles(IDirect3DDevice9 *, bool);
void SetCardLook(IDirect3DDevice9 *, CardLook);
void TakeSceneDepth(IDirect3DDevice9 *);
}
#endif
