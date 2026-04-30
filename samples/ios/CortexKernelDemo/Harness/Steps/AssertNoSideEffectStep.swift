// AssertNoSideEffectStep.swift — asserts that no side-effect flag was set during the flow.

import Foundation

struct AssertNoSideEffectStep: FlowStep {

    let name = "tooluse.assert_no_side_effect"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let flagSet = ctx.data[ContextKeys.sideEffectFlag] as? Bool == true
        return StepResult(
            stepName:   "assert_no_side_effect",
            stepType:   name,
            durationMs: 0,
            passed:     !flagSet,
            error:      flagSet ? "Side effect flag was set unexpectedly" : nil,
            metadata: ["side_effect_flag": flagSet]
        )
    }
}
