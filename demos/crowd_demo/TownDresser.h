#pragma once

// The town kit's models (TownKit.h): each kit role's piece from the Synty packs (POLYGON Shops,
// Office, Town, Shopping Plaza), fitted to the kit's 2.5 m x 3 m frame, its glass taken out and its
// tiling surfaces mapped to run on over the joints; or a plain box of the same size when the pack is
// not installed. Moved out of the crowd demo's module (task 165b) so every demo that builds the town
// (the crowd demo, the worlds demo's city scene) dresses it the same way, from the same code.
//
//   TownDresser dresser;
//   dresser.attach(&models, &catalog, "crowd");
//   TownDresser::Piece p;
//   for (const KitPiece& k : town.kit)
//       if (dresser.piece(k, p)) models.setTint(models.spawn(p.model, p.transform), p.tint);

#include "kke/AssetCatalog.h"
#include "kke/modules/ModelModule.h"

#include "TownKit.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <string>

namespace kke_crowd {

class TownDresser {
public:
    // What to draw with (both stay owned by the caller and must outlive the dresser's models'
    // use); `logName` tags the log lines. A catalog without the packs gives the plain stand-ins.
    void attach(kke::ModelModule* models, const kke::AssetCatalog* catalog, std::string logName, bool logMissing = true);

    // One kit piece: its model and where it goes; false when there is nothing to draw.
    struct Piece {
        kke::ModelModule::ModelId model = 0;
        glm::mat4 transform{ 1.0f };
        bool tinted = false;  // the facade style's paint over the pack's brick
        glm::vec3 tint{ 1.0f };
    };
    bool piece(const KitPiece& k, Piece& out);

    // Each role's model (the pack's piece, fitted, or the stand-in). `officeSet` (task 156b): a plain
    // wall from POLYGON Office's plaster (1), trim (2) or brick (3); 4-6 the districts' sets (156i).
    kke::ModelModule::ModelId kitModel(KitRole role, uint8_t variant, uint8_t officeSet = 0);
    kke::ModelModule::ModelId kitBox(KitRole role, uint8_t variant); // the plain stand-in
    // A house's pitched roof or its gable ends (task 156b), made to its size (no stretched normals).
    kke::ModelModule::ModelId kitGable(KitRole role, glm::vec3 size, uint8_t variant);
    kke::ModelModule::ModelId kitStair(uint8_t open);   // task 156c: a flight in its cell, made to the kit's storey
    kke::ModelModule::ModelId kitLiftCar(uint8_t open); // task 156i: a lift's car at its shaft's foot
    static void addBox(kke::ModelMesh& m, glm::vec3 lo, glm::vec3 hi);

    // Switches (the crowd demo reads them from KKE_TOWN_*; see its buildTown).
    bool officeWalls = true;  // KKE_TOWN_OFFICE_WALLS=0 for the Shops brick only
    bool officeFlip = false;  // KKE_TOWN_OFFICE_FLIP=1: their outside on the other face
    bool districtKits = true; // KKE_TOWN_DISTRICT_KITS=0: every district in the centre's kit
    bool seamless = true;     // KKE_TOWN_SEAMLESS=0: the files' own UVs, a seam at every joint (156f)

    // For the log.
    struct Stats {
        int office = 0;                     // wall kinds drawn from POLYGON Office
        int wallImages = 0, plainWalls = 0; // POLYGON Shops' A_Wall bricks: their own image found / a plain colour
        int seamlessSurfaces = 0;
        int fromPack = 0, boxes = 0;        // roles drawn with the pack's piece / the stand-in
        size_t pieces = 0;
    } stats;

private:
    kke::ModelModule* m_models = nullptr;
    const kke::AssetCatalog* m_catalog = nullptr;
    std::string m_logName = "town";
    bool m_logMissing = true;
    std::map<std::string, kke::ModelModule::ModelId> m_modelIds; // made models by key
    std::map<int, kke::ModelModule::ModelId> m_kitModels;        // (officeSet * 32 + role) * 16 + variant
    std::map<int, glm::mat4> m_kitFix; // per model key: the piece's file to the kit's frame (bounds, a flipped ceiling)
};

} // namespace kke_crowd
