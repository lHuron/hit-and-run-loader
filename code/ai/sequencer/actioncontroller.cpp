//-----------------------------------------------------------------------------
// Copyright (C) 2001 Radical Entertainment Ltd.  All rights reserved.
//
// actioncontroller.cpp
//
// Description: This class contains two sequencers, and handles
//              retrieval and swapping of these sequencers transparently.
//
// Modification History:
//  + Created Aug 14, 2001 -- Gary Keong
//      - Snapshot from Hair Club (rev 1) Owner: Bryan Brandt
//-----------------------------------------------------------------------------

#include <ai/sequencer/actioncontroller.h>
#include <raddebug.hpp>

//---------------------------------------------------------------------
// ActionController class
//---------------------------------------------------------------------

ActionController::ActionController():
	m_pCurrentSequencer(m_Sequencers + 1),
	m_pNextSequencer(m_Sequencers)
{
}

ActionController::~ActionController()
{
}

void ActionController::Clear()
{
	m_Sequencers[0].Clear();
	m_Sequencers[1].Clear();
}

bool ActionController::HasValidSequencerPointers() const
{
	const Sequencer* const first = m_Sequencers;
	const Sequencer* const second = m_Sequencers + 1;
	const bool currentValid =
		m_pCurrentSequencer == first || m_pCurrentSequencer == second;
	const bool nextValid =
		m_pNextSequencer == first || m_pNextSequencer == second;
	return currentValid && nextValid && m_pCurrentSequencer != m_pNextSequencer;
}

void ActionController::RepairSequencerPointers()
{
	if (HasValidSequencerPointers())
	{
		return;
	}

	Sequencer* const first = m_Sequencers;
	Sequencer* const second = m_Sequencers + 1;
	const bool currentValid =
		m_pCurrentSequencer == first || m_pCurrentSequencer == second;
	const bool nextValid =
		m_pNextSequencer == first || m_pNextSequencer == second;

	if (!currentValid && !nextValid)
	{
		m_pCurrentSequencer = second;
		m_pNextSequencer = first;
	}
	else if (!currentValid)
	{
		m_pCurrentSequencer = (m_pNextSequencer == first) ? second : first;
	}
	else if (!nextValid)
	{
		m_pNextSequencer = (m_pCurrentSequencer == first) ? second : first;
	}
	else
	{
		// Both pointers are valid but alias the same sequencer.
		m_pNextSequencer = (m_pCurrentSequencer == first) ? second : first;
	}

	rReleasePrintf("[ModLoader] ActionController: invalid sequencer pointers recovered\n");
}

Sequencer* ActionController::GetCurrentSequencer()
{
	RepairSequencerPointers();
	return m_pCurrentSequencer;
}

Sequencer* ActionController::GetNextSequencer()
{
	RepairSequencerPointers();
	return m_pNextSequencer;
}

bool ActionController::IsBusy() const
{
	if (!HasValidSequencerPointers())
	{
		return false;
	}
	return m_pCurrentSequencer->IsBusy() || m_pNextSequencer->IsBusy();
}

void ActionController::WakeUp(float time)
{
	RepairSequencerPointers();
    if (!m_pCurrentSequencer->IsBusy() && m_pNextSequencer->IsBusy())
	{
		// swap sequencers
		m_pNextSequencer = m_pCurrentSequencer;

		if (m_pNextSequencer == m_Sequencers)
		{
			m_pCurrentSequencer = (m_Sequencers + 1);
		}
		else
		{
			m_pCurrentSequencer = m_Sequencers;
		}

		// clear old sequencer so it's ready for new input
		m_pNextSequencer->Clear();
	}

	m_pCurrentSequencer->WakeUp(time);
}

void ActionController::DoSimulation(float time)
{
	RepairSequencerPointers();
	m_pCurrentSequencer->DoSimulation(time);
}

void ActionController::Update(float time)
{
	RepairSequencerPointers();
	m_pCurrentSequencer->Update(time);
}

// End of file.
