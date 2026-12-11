#pragma once
// Ein Include fuer alles. Wer nur einen Teil braucht, nimmt die Einzel-Header.
//
//   core       Log, Config(INI), Bytes, ECS, Transform          (keine Abhaengigkeit)
//   resources  Packs/AssetFiles, glTF-Modelle, Animation        (nur Dateien und CPU, kein GL)
//   physics    Kollision (AABB, Raycast)                        (nur glm)
//   net        UDP/Loopback-Transport                           (ENet)
//   window     Fenster + Input                                  (SDL3)
//   renderer   Shader, Texturen, Meshes, Renderer               (OpenGL)

#include "core/Bytes.h"
#include "core/Config.h"
#include "core/Ecs.h"
#include "core/Log.h"
#include "core/Math.h"  // Vec3/Mat4, Transform, Strahlen, perspective/lookAt ...

#include "resources/Animator.h"
#include "resources/AssetFiles.h"
#include "resources/Model.h"
#include "resources/ShaderSource.h"
#include "resources/Shapes.h"

#include "physics/Collision.h"
#include "physics3d/Physics3D.h"   // braucht ENGINE_PHYSICS3D=ON (Standard)

#include "net/Net.h"

#include "window/Actions.h"
#include "window/Input.h"
#include "window/Window.h"

#include "renderer/GpuMesh.h"
#include "renderer/Renderer.h"
#include "renderer/Resources.h"
#include "renderer/Shader.h"
#include "renderer/Font.h"
#include "renderer/Scene.h"
#include "renderer/Texture.h"

#include "ui/Ui.h"

#include "audio/Audio.h"

#include "app/App.h"        // optionale Huelle: Fenster+Packs+Renderer in einem Objekt
#include "app/FlyCamera.h"  // optionale Kamera-Steuerung
#include "app/SceneFile.h"  // Szene aus scenes/*.scene
