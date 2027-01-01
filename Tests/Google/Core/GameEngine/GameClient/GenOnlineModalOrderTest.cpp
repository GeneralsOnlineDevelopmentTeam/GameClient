#include <gtest/gtest.h>

#include "GameClient/GameWindowManager.h"

namespace
{
	class OrderManager : public GameWindowManagerDummy
	{
	public:
		GameWindow *add()
		{
			GameWindow *window = allocateNewWindow();
			linkWindow(window);
			return window;
		}

		void remove(GameWindow *window)
		{
			winUnsetModal(window);
			unlinkWindow(window);
			deleteInstance(window);
		}
	};
}

class GenOnlineModalOrder : public testing::Test
{
protected:
	virtual void SetUp() override
	{
		m_previousWindows = TheWindowManager;
		TheWindowManager = &m_windows;
		m_menu = m_windows.add();
		m_dialog = m_windows.add();
		m_windows.winSetModal(m_dialog);
		m_box = m_windows.add();
	}

	virtual void TearDown() override
	{
		m_windows.remove(m_box);
		m_windows.remove(m_dialog);
		m_windows.remove(m_menu);
		TheWindowManager = m_previousWindows;
	}

	OrderManager m_windows;
	GameWindowManager *m_previousWindows;
	GameWindow *m_menu;
	GameWindow *m_dialog;
	GameWindow *m_box;
};

TEST_F(GenOnlineModalOrder, AWindowWithoutInputStaysBehindTheModalWindow)
{
	m_box->winBringToTop();
	EXPECT_EQ(m_windows.winGetWindowList(), m_dialog);
}

TEST_F(GenOnlineModalOrder, TheWindowThatTakesTheInputIsInFront)
{
	m_box->winBringToTop();
	m_windows.winSetModal(m_box);
	EXPECT_EQ(m_windows.winGetWindowList(), m_box);

	m_box->winBringToTop();
	EXPECT_EQ(m_windows.winGetWindowList(), m_box);
}

TEST_F(GenOnlineModalOrder, AnOlderModalWindowStaysBehindTheNewestOne)
{
	m_windows.winSetModal(m_box);
	m_dialog->winBringToTop();
	EXPECT_EQ(m_windows.winGetWindowList(), m_box);

	m_windows.winSetModal(m_dialog);
	EXPECT_EQ(m_windows.winGetWindowList(), m_dialog);
}
