#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <memory>
#include <vector>

/**
    The physics of the object: a 3D shape covered with a net of points joined by springs.
    Its natural vibrations (modes) come from the eigenvectors of the net's Laplacian (stiffness) matrix:
      - eigenvector m  = the shape of mode m (how much every point moves in it)
      - eigenvalue  m  = how stiff that shape is -> its frequency = lambda^p, where p goes from
                         0.5 (a skin / membrane: tones close together) to 1.0 (a stiff plate: tones far apart).
    Nobody picks the tones: they follow from the geometry. A different shape = a different sound.
*/
namespace modal
{
constexpr int maxModes = 96;
constexpr int usedModes = 40;     // the prototype rang 40 modes: more = brighter and harsher

struct Shape
{
    int solid = 4;                 // 0 tetrahedron, 1 cube, 2 octahedron, 3 dodecahedron, 4 icosahedron, 5 sphere, 6 ring
    float width = 1.0f, height = 1.0f, twist = 0.0f, dents = 0.0f;
    bool operator== (const Shape&) const = default;
};

struct P3 { float x = 0, y = 0, z = 0; };

/** Everything the sound and the screen need, worked out once per shape. */
struct Model
{
    Shape shape;
    std::vector<P3> nodes;                          // the net's points
    std::vector<std::pair<int, int>> edges;         // the springs
    std::vector<std::vector<P3>> faces;             // the solid's faces (deformed) for drawing
    std::vector<float> eigen;                       // maxModes eigenvalues of the spring net (0 = not there)
    float maxDiag = 1.0f;                           // the stiffest point's spring sum (scales the plate term)
    std::vector<float> modeShape;                   // nodes.size() x maxModes, normalised to max |1|
    std::vector<int> order;                         // the nodes in a sweep order (POSITION 0..1 walks over the object)
    int micL = 0, micR = 0;                         // where the two "microphones" sit (STEREO moves them apart)
    float at (int node, int mode) const noexcept { return modeShape[(size_t) node * maxModes + (size_t) mode]; }
    int nodeFor (float position) const noexcept
    {
        if (order.empty()) return 0;
        return order[(size_t) juce::jlimit (0, (int) order.size() - 1, juce::roundToInt (position * (float) (order.size() - 1)))];
    }
};

/** Builds a model (takes a few ms to ~100 ms; call it off the audio thread). */
std::shared_ptr<const Model> build (const Shape&);

/** Deforms a point of the solid the same way the model does (so the screen matches the sound). */
P3 deform (P3 p, const Shape&);

/** Works out models in the background: ask for a shape, pick up the newest finished model. */
class Builder : private juce::Thread
{
public:
    Builder();
    ~Builder() override;
    void request (const Shape&);
    std::shared_ptr<const Model> latest() const;
    void buildNow (const Shape&);      // never blocks for long (a spin lock around a pointer copy)
private:
    void run() override;
    juce::CriticalSection wantLock;
    Shape wanted;
    bool hasWanted = false;
    mutable juce::SpinLock modelLock;
    std::shared_ptr<const Model> model;
    juce::WaitableEvent wake;
    std::vector<std::shared_ptr<const Model>> keep;
};
} // namespace modal
