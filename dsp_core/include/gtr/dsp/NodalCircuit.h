#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>
#include <utility>

namespace gtr
{

/** Solves a small circuit of resistors, capacitors and semiconductor junctions sample by sample.
    The parts are entered like a netlist, build() inverts the network once, and process() then only has to find the currents
    of the junctions with Newton's method. Capacitors follow the trapezoidal rule. Because their state is a current that does
    not depend on the resistors, potentiometers can move while the circuit is playing.
    None of the functions allocates. build() costs a few microseconds, so call it once per block at most.
    @tparam NumNodes Nodes besides ground. They are numbered from 0.
    @tparam NumCapacitors Number of capacitors.
    @tparam NumInputs Number of voltage sources.
    @tparam NumJunctions Number of diode junctions. A transistor counts as two.
    @tparam NumOutputs Number of voltages of interest. */
template <int NumNodes, int NumCapacitors, int NumInputs, int NumJunctions, int NumOutputs>
class NodalCircuit
{
    template <int Size>
    using Vector = std::array<double, size_t(Size)>;
    template <int Rows, int Columns>
    using Matrix = std::array<Vector<Columns>, size_t(Rows)>;

public:
    static constexpr int kGround = -1; ///< Reference for all voltages.

    /** Current of a junction: saturation * (exp(v / slope) - 1), or a pair of them facing each other. */
    struct Junction
    {
        double saturation = 1e-14; ///< Saturation current in amperes.
        double slope = 0.02585;    ///< Emission coefficient times thermal voltage.
        bool antiparallel = false; ///< Two junctions that face each other.
    };

    /** Values of a bipolar transistor. */
    struct Transistor
    {
        double saturation = 1e-14; ///< Saturation current in amperes.
        double forwardGain = 200;  ///< Current gain in normal operation.
        double reverseGain = 4;    ///< Current gain with collector and emitter exchanged.
        bool pnp = false;          ///< Otherwise npn.
    };

    /** Everything that changes from sample to sample. */
    struct State
    {
        Vector<NumCapacitors> capacitor{}; ///< History of the capacitors.
        Vector<NumJunctions> junction{};   ///< Voltages of the junctions, where the next search starts.
        Vector<NumOutputs> output{};       ///< Results of the last sample in volts.
    };

    /** Starts a new netlist.
        @param newSampleRate In hertz. 0 opens all capacitors, which gives the operating point. */
    void begin(double newSampleRate) noexcept
    {
        *this = {};
        rate = newSampleRate;
        for (size_t node = 0; node < NumNodes; ++node)
            network[node][node] = 1e-12; // keeps nodes that only capacitors hold from floating
    }

    /** Adds a resistor.
        @param a    A node, or kGround.
        @param b    A node, or kGround.
        @param ohms Above 0. */
    void resistor(int a, int b, double ohms) noexcept { conductance(a, b, 1.0 / ohms); }

    /** Adds a resistor from a node to the output of an ideal follower.
        @param node    One end of the resistor.
        @param follows Input of the follower.
        @param ohms    Above 0. */
    void resistorToFollower(int node, int follows, double ohms) noexcept
    {
        network[size_t(node)][size_t(node)] += 1.0 / ohms;
        network[size_t(node)][size_t(follows)] -= 1.0 / ohms;
    }

    /** Adds a capacitor.
        @param index  From 0 to NumCapacitors - 1, each one once.
        @param a      A node, or kGround.
        @param b      A node, or kGround.
        @param farads Above 0. */
    void capacitor(int index, int a, int b, double farads) noexcept
    {
        const auto g = 2.0 * farads * rate;
        capacitorConductance[size_t(index)] = g;
        conductance(a, b, g);
        inject(capacitorInjection, a, index, 1.0);
        inject(capacitorInjection, b, index, -1.0);
        probe(capacitorProbe[size_t(index)], a, b);
    }

    /** Adds a voltage source behind a resistor.
        @param index Position in the inputs of process().
        @param node  Where the resistor ends.
        @param ohms  Above 0. */
    void input(int index, int node, double ohms) noexcept
    {
        conductance(node, kGround, 1.0 / ohms);
        inputInjection[size_t(node)][size_t(index)] += 1.0 / ohms;
    }

    /** Adds a diode.
        @param index   From 0 to NumJunctions - 1, each one once.
        @param anode   A node, or kGround.
        @param cathode A node, or kGround.
        @param type    Its values. */
    void junction(int index, int anode, int cathode, const Junction& type) noexcept
    {
        junctions[size_t(index)] = type;
        probe(junctionProbe[size_t(index)], anode, cathode);
        inject(junctionInjection, anode, index, -1.0);
        inject(junctionInjection, cathode, index, 1.0);
    }

    /** Adds a transistor after the Ebers-Moll model.
        @param index     Takes the junctions `index` and `index + 1`.
        @param collector A node, or kGround.
        @param base      A node, or kGround.
        @param emitter   A node, or kGround.
        @param type      Its values. */
    void transistor(int index, int collector, int base, int emitter, const Transistor& type) noexcept
    {
        const auto sign = type.pnp ? -1.0 : 1.0;
        const auto add = [&](int junctionIndex, int near, int far, double gain)
        {
            junctions[size_t(junctionIndex)] = {type.saturation, 0.02585, false};
            type.pnp ? probe(junctionProbe[size_t(junctionIndex)], near, base)
                     : probe(junctionProbe[size_t(junctionIndex)], base, near);
            inject(junctionInjection, base, junctionIndex, -sign / gain);
            inject(junctionInjection, far, junctionIndex, -sign);
            inject(junctionInjection, near, junctionIndex, sign * (1.0 + 1.0 / gain));
        };
        add(index, emitter, collector, type.forwardGain);
        add(index + 1, collector, emitter, type.reverseGain);
    }

    /** Makes the voltage between two nodes available in State::output.
        @param index Position in State::output.
        @param a     A node, or kGround.
        @param b     A node, or kGround. */
    void output(int index, int a, int b = kGround) noexcept { probe(outputProbe[size_t(index)], a, b); }

    /** Finishes the netlist. Necessary after every change and before process(). */
    void build() noexcept
    {
        const auto inverse = invert(network);
        const auto connect = [&](const auto& probes, auto& fromInput, auto& fromCapacitor, auto& fromJunction)
        {
            const auto transfer = multiply(probes, inverse);
            fromInput = multiply(transfer, inputInjection);
            fromCapacitor = multiply(transfer, capacitorInjection);
            fromJunction = multiply(transfer, junctionInjection);
        };
        connect(junctionProbe, junctionInput, junctionCapacitor, junctionJunction);
        connect(capacitorProbe, capacitorInput, capacitorCapacitor, capacitorJunction);
        connect(outputProbe, outputInput, outputCapacitor, outputJunction);
    }

    /** Calculates the next sample.
        @param state         Moves on by one sample and receives the outputs.
        @param inputs        The voltages of all sources.
        @param maxIterations Limits the time for a sample that is hard to solve. */
    void process(State& state, const Vector<NumInputs>& inputs, int maxIterations = 24) const noexcept
    {
        const auto currents = solveJunctions(state, inputs, maxIterations);
        for (size_t k = 0; k < NumOutputs; ++k)
            state.output[k] =
                dot(outputInput[k], inputs) + dot(outputCapacitor[k], state.capacitor) + dot(outputJunction[k], currents);
        Vector<NumCapacitors> next;
        for (size_t k = 0; k < NumCapacitors; ++k)
            next[k] = 2.0 * capacitorConductance[k] *
                          (dot(capacitorInput[k], inputs) + dot(capacitorCapacitor[k], state.capacitor) +
                           dot(capacitorJunction[k], currents)) -
                      state.capacitor[k];
        state.capacitor = next;
    }

    /** An output without the junctions and without moving on. Lets the caller close a loop around the circuit.
        @param index  Position in State::output.
        @param state  The state before this sample.
        @param inputs The voltages of all sources.
        @return Voltage. */
    [[nodiscard]] double openOutput(int index, const State& state, const Vector<NumInputs>& inputs) const noexcept
    {
        return dot(outputInput[size_t(index)], inputs) + dot(outputCapacitor[size_t(index)], state.capacitor);
    }
    /** How strongly a source acts on an output within the same sample.
        @param index      Position in State::output.
        @param inputIndex Position in the inputs of process().
        @return Volt per volt. */
    [[nodiscard]] double outputPerInput(int index, int inputIndex) const noexcept
    {
        return outputInput[size_t(index)][size_t(inputIndex)];
    }

    /** The state after the circuit has been switched on for a long time.
        @param resting The same netlist, built with a sample rate of 0.
        @param inputs  The constant voltages of all sources.
        @return Start for process() without a thump. */
    [[nodiscard]] State restingState(const NodalCircuit& resting, const Vector<NumInputs>& inputs) const noexcept
    {
        State state;
        const auto currents = resting.solveJunctions(state, inputs, 500);
        for (size_t k = 0; k < NumCapacitors; ++k)
            state.capacitor[k] =
                capacitorConductance[k] * (dot(resting.capacitorInput[k], inputs) + dot(resting.capacitorJunction[k], currents));
        for (size_t k = 0; k < NumOutputs; ++k)
            state.output[k] = dot(resting.outputInput[k], inputs) + dot(resting.outputJunction[k], currents);
        return state;
    }

private:
    template <size_t Size>
    static double dot(const std::array<double, Size>& a, const std::array<double, Size>& b) noexcept
    {
        double sum = 0;
        for (size_t i = 0; i < Size; ++i)
            sum += a[i] * b[i];
        return sum;
    }

    template <size_t Rows, size_t Inner, size_t Columns>
    static auto multiply(const std::array<std::array<double, Inner>, Rows>& a,
                         const std::array<std::array<double, Columns>, Inner>& b) noexcept
    {
        std::array<std::array<double, Columns>, Rows> result{};
        for (size_t row = 0; row < Rows; ++row)
            for (size_t k = 0; k < Inner; ++k)
                for (size_t column = 0; column < Columns; ++column)
                    result[row][column] += a[row][k] * b[k][column];
        return result;
    }

    static Matrix<NumNodes, NumNodes> invert(Matrix<NumNodes, NumNodes> a) noexcept
    {
        Matrix<NumNodes, NumNodes> result{};
        for (size_t i = 0; i < NumNodes; ++i)
            result[i][i] = 1.0;
        for (size_t pivot = 0; pivot < NumNodes; ++pivot)
        {
            auto best = pivot;
            for (auto row = pivot + 1; row < NumNodes; ++row)
                if (std::abs(a[row][pivot]) > std::abs(a[best][pivot]))
                    best = row;
            std::swap(a[pivot], a[best]);
            std::swap(result[pivot], result[best]);
            const auto scale = 1.0 / a[pivot][pivot];
            for (size_t column = 0; column < NumNodes; ++column)
            {
                a[pivot][column] *= scale;
                result[pivot][column] *= scale;
            }
            for (size_t row = 0; row < NumNodes; ++row)
            {
                if (row == pivot)
                    continue;
                const auto factor = a[row][pivot];
                for (size_t column = 0; column < NumNodes; ++column)
                {
                    a[row][column] -= factor * a[pivot][column];
                    result[row][column] -= factor * result[pivot][column];
                }
            }
        }
        return result;
    }

    void conductance(int a, int b, double g) noexcept
    {
        for (const auto& [self, other] : {std::pair{a, b}, std::pair{b, a}})
        {
            if (self == kGround)
                continue;
            network[size_t(self)][size_t(self)] += g;
            if (other != kGround)
                network[size_t(self)][size_t(other)] -= g;
        }
    }

    template <typename Injection>
    static void inject(Injection& injection, int node, int index, double amount) noexcept
    {
        if (node != kGround)
            injection[size_t(node)][size_t(index)] += amount;
    }

    /** Makes a row of a probe matrix measure the voltage from b to a. */
    static void probe(Vector<NumNodes>& row, int a, int b) noexcept
    {
        if (a != kGround)
            row[size_t(a)] += 1.0;
        if (b != kGround)
            row[size_t(b)] -= 1.0;
    }

    /** Current and conductance of a junction. */
    static std::pair<double, double> evaluate(const Junction& type, double voltage) noexcept
    {
        const auto forward = type.saturation * std::exp(std::min(voltage / type.slope, 80.0));
        if (!type.antiparallel)
            return {forward - type.saturation, forward / type.slope};
        const auto backward = type.saturation * std::exp(std::min(-voltage / type.slope, 80.0));
        return {forward - backward, (forward + backward) / type.slope};
    }

    /** Follows the exponential instead of its tangent when a junction opens, as circuit simulators do. */
    static double limitStep(const Junction& type, double from, double to) noexcept
    {
        const auto knee = type.slope * std::log(type.slope / (1.4142 * type.saturation));
        const auto mirrored = type.antiparallel && to < 0;
        const auto start = mirrored ? -from : from, end = mirrored ? -to : to;
        if (end <= knee || std::abs(end - start) <= 2 * type.slope)
            return to;
        const auto limited = start > 0 && end > start ? start + type.slope * std::log1p((end - start) / type.slope)
                             : start > 0              ? end
                                                      : knee;
        return mirrored ? -limited : limited;
    }

    /** Finds the voltages of the junctions, stores them as the next starting point and returns the currents. */
    Vector<NumJunctions> solveJunctions(State& state, const Vector<NumInputs>& inputs, int maxIterations) const noexcept
    {
        Vector<NumJunctions> open{}, current{};
        for (size_t k = 0; k < NumJunctions; ++k)
            open[k] = dot(junctionInput[k], inputs) + dot(junctionCapacitor[k], state.capacitor);

        auto& voltage = state.junction;
        for (int iteration = 0; iteration < maxIterations && NumJunctions > 0; ++iteration)
        {
            Vector<NumJunctions> slope{}, step{};
            for (size_t k = 0; k < NumJunctions; ++k)
                std::tie(current[k], slope[k]) = evaluate(junctions[k], voltage[k]);

            Matrix<NumJunctions, NumJunctions> jacobian{};
            for (size_t row = 0; row < NumJunctions; ++row)
            {
                step[row] = open[row] + dot(junctionJunction[row], current) - voltage[row];
                for (size_t column = 0; column < NumJunctions; ++column)
                    jacobian[row][column] = (row == column ? 1.0 : 0.0) - junctionJunction[row][column] * slope[column];
            }
            solveInPlace(jacobian, step);

            double largest = 0;
            for (size_t k = 0; k < NumJunctions; ++k)
            {
                const auto next = limitStep(junctions[k], voltage[k], voltage[k] + step[k]);
                const auto change = next - voltage[k];
                current[k] += slope[k] * change; // consistent with the linearised network
                largest = std::max(largest, std::abs(change));
                voltage[k] = next;
            }
            if (largest < 1e-4)
                break; // the error is quadratic in the last step, so it is below a microvolt now
        }
        return current;
    }

    static void solveInPlace(Matrix<NumJunctions, NumJunctions>& a, Vector<NumJunctions>& b) noexcept
    {
        for (size_t pivot = 0; pivot < NumJunctions; ++pivot)
        {
            auto best = pivot;
            for (auto row = pivot + 1; row < NumJunctions; ++row)
                if (std::abs(a[row][pivot]) > std::abs(a[best][pivot]))
                    best = row;
            std::swap(a[pivot], a[best]);
            std::swap(b[pivot], b[best]);
            for (auto row = pivot + 1; row < NumJunctions; ++row)
            {
                const auto factor = a[row][pivot] / a[pivot][pivot];
                for (auto column = pivot; column < NumJunctions; ++column)
                    a[row][column] -= factor * a[pivot][column];
                b[row] -= factor * b[pivot];
            }
        }
        for (size_t row = NumJunctions; row-- > 0;)
        {
            for (auto column = row + 1; column < NumJunctions; ++column)
                b[row] -= a[row][column] * b[column];
            b[row] /= a[row][row];
        }
    }

    double rate = 0;
    std::array<Junction, size_t(NumJunctions)> junctions{};

    // Netlist
    Matrix<NumNodes, NumNodes> network{};
    Matrix<NumNodes, NumInputs> inputInjection{};
    Matrix<NumNodes, NumCapacitors> capacitorInjection{};
    Matrix<NumNodes, NumJunctions> junctionInjection{};
    Matrix<NumJunctions, NumNodes> junctionProbe{};
    Matrix<NumCapacitors, NumNodes> capacitorProbe{};
    Matrix<NumOutputs, NumNodes> outputProbe{};
    Vector<NumCapacitors> capacitorConductance{};

    // Result of build(): what every source, capacitor and junction contributes to every voltage of interest
    Matrix<NumJunctions, NumInputs> junctionInput{};
    Matrix<NumJunctions, NumCapacitors> junctionCapacitor{};
    Matrix<NumJunctions, NumJunctions> junctionJunction{};
    Matrix<NumCapacitors, NumInputs> capacitorInput{};
    Matrix<NumCapacitors, NumCapacitors> capacitorCapacitor{};
    Matrix<NumCapacitors, NumJunctions> capacitorJunction{};
    Matrix<NumOutputs, NumInputs> outputInput{};
    Matrix<NumOutputs, NumCapacitors> outputCapacitor{};
    Matrix<NumOutputs, NumJunctions> outputJunction{};
};

} // namespace gtr
