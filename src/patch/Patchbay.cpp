#include "Patchbay.h"

#include <algorithm>

Patchbay::Patchbay()
{
    modules = { &chipModule, &keysModule, &oscillatorModule, &filterModule, &envelopeModule, &vcaModule, &lfoModule, &multModule, &outputModule };

    for (int m = 0; m < moduleCount; ++m)
    {
        modules[(size_t) m]->resetParams();

        for (int p = 0; p < Patch::maxPorts; ++p)
            out[m][p] = outputBuffers[(size_t) (m * Patch::maxPorts + p)].data();
    }

    keysModule.setSource (nullptr, nullptr, nullptr);
    rebuild();
}

void Patchbay::prepare (double sampleRate, int maximumBlock)
{
    keyGate.assign ((size_t) maximumBlock, 0.0f);
    keyPitch.assign ((size_t) maximumBlock, 0.0f);
    keyVelocity.assign ((size_t) maximumBlock, 0.0f);
    keysModule.setSource (keyGate.data(), keyPitch.data(), keyVelocity.data());

    for (auto* m : modules)
        m->prepare (sampleRate);

    reset();
}

void Patchbay::reset()
{
    for (auto* m : modules)
        m->reset();

    for (auto& b : outputBuffers)
        b.fill (0.0f);
}

Patchbay::Jack Patchbay::normalFor (Jack input)
{
    switch (input.module)
    {
        case filter:     if (input.port == 0) return { chip, 9 };       // In ← Chip mix
                         if (input.port == 1) return { envelope, 0 };   // Cutoff ← Envelope (Mod amount a zero)
                         break;
        case vca:        if (input.port == 0) return { filter, 0 };     // In ← Filter Low
                         break;
        case envelope:   if (input.port == 0) return { keys, 0 };       // Gate ← Keys Gate
                         break;
        case oscillator: if (input.port == 0) return { keys, 1 };       // Pitch ← Keys Pitch
                         break;
        case output:     if (input.port == 0) return { chip, 10 };      // Left ← Mix L: il chip com'è
                         if (input.port == 1) return { chip, 11 };      // Right ← Mix R (se a Left non arriva un cavo)
                         break;
        default:         break;
    }

    return {};
}

bool Patchbay::isValidOutput (Jack j) const
{
    return j.module >= 0 && j.module < moduleCount && j.port >= 0 && j.port < modules[(size_t) j.module]->numOutputs();
}

bool Patchbay::isValidInput (Jack j) const
{
    return j.module >= 0 && j.module < moduleCount && j.port >= 0 && j.port < modules[(size_t) j.module]->numInputs();
}

bool Patchbay::connect (Jack from, Jack to)
{
    if (! isValidOutput (from) || ! isValidInput (to))
        return false;

    cableList.erase (std::remove_if (cableList.begin(), cableList.end(), [&] (const Cable& c) { return c.from == from || c.to == to; }),
                     cableList.end());
    cableList.push_back ({ from, to });
    rebuild();
    return true;
}

void Patchbay::disconnectInput (Jack to)
{
    cableList.erase (std::remove_if (cableList.begin(), cableList.end(), [&] (const Cable& c) { return c.to == to; }), cableList.end());
    rebuild();
}

void Patchbay::disconnectOutput (Jack from)
{
    cableList.erase (std::remove_if (cableList.begin(), cableList.end(), [&] (const Cable& c) { return c.from == from; }), cableList.end());
    rebuild();
}

void Patchbay::clearCables()
{
    cableList.clear();
    rebuild();
}

Patchbay::Jack Patchbay::sourceFor (Jack input) const
{
    for (const auto& c : cableList)
        if (c.to == input)
            return c.from;

    // Output Right senza cavo: con un cavo in Left, quello che arriva a Left; se no lo stereo del chip (Mix R; per i
    // chip mono è Chip mix, come a sinistra)
    if (input.module == output && input.port == 1)
        for (const auto& c : cableList)
            if (c.to == Jack { output, 0 })
                return c.from;

    return normalFor (input);
}

void Patchbay::rebuild()
{
    // Uno schema libero: né quello in attesa, né quello che usa il thread audio. Prima quello in attesa: se il
    // thread audio lo prende proprio adesso, diventa quello in uso e lo leggiamo subito dopo
    const auto waiting = pending.load();
    const auto inUse = active.load();
    int slot = 0;

    while (slot == inUse || slot == waiting)
        ++slot;

    auto& plan = plans[slot];

    // Da dove arriva ogni ingresso, e chi dipende da chi
    Jack source[moduleCount][Patch::maxPorts] {};
    bool dependsOn[moduleCount][moduleCount] {};

    for (int m = 0; m < moduleCount; ++m)
        for (int p = 0; p < modules[(size_t) m]->numInputs(); ++p)
        {
            source[m][p] = sourceFor ({ m, p });
            plan.in[m][p] = source[m][p].isValid() ? out[source[m][p].module][source[m][p].port] : zeros.data();

            if (source[m][p].isValid() && source[m][p].module != m)
                dependsOn[m][source[m][p].module] = true;
        }

    // L'ordine: prima chi non aspetta nessuno. Se tutti aspettano qualcuno c'è un giro chiuso: si parte dal modulo
    // col numero più basso, e quello che gli arriva dal giro lo legge dal pezzetto prima
    bool done[moduleCount] {};
    feedback.clear();

    for (int position = 0; position < moduleCount; ++position)
    {
        int next = -1;

        for (int m = 0; m < moduleCount && next < 0; ++m)
        {
            if (done[m])
                continue;

            bool ready = true;

            for (int d = 0; d < moduleCount && ready; ++d)
                ready = ! (dependsOn[m][d] && ! done[d]);

            if (ready)
                next = m;
        }

        const auto breaksLoop = next < 0;

        if (breaksLoop)
            for (int m = 0; m < moduleCount && next < 0; ++m)
                if (! done[m])
                    next = m;

        plan.order[position] = next;
        done[next] = true;

        // Gli ingressi che leggono un modulo non ancora fatto (anche uno che si legge da solo): sono i giri chiusi
        for (int p = 0; p < modules[(size_t) next]->numInputs(); ++p)
        {
            const auto from = source[next][p];

            if (from.isValid() && (! done[from.module] || from.module == next))
            {
                const Jack to { next, p };
                const auto isCable = std::any_of (cableList.begin(), cableList.end(), [&] (const Cable& c) { return c.to == to; });
                feedback.push_back ({ from, to, ! isCable });
            }
        }
    }

    pending.store (slot);
}

void Patchbay::process (int numSamples, float* left, float* right) noexcept
{
    const auto next = pending.exchange (-1);

    if (next >= 0)
        active.store (next);

    const auto& plan = plans[active.load()];

    for (int position = 0; position < numSamples; position += Patch::subBlock)
    {
        const auto n = std::min (Patch::subBlock, numSamples - position);
        chipModule.setPosition (position);
        keysModule.setPosition (position);

        for (const auto m : plan.order)
            modules[(size_t) m]->process (plan.in[m], out[m], n);

        std::copy_n (outputModule.left.data(), n, left + position);
        std::copy_n (outputModule.right.data(), n, right + position);
        lastCount = std::max (1, n);
    }
}
