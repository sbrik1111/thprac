// Adapted from the existing TH06 pause menu.
    class THPauseMenu : public Gui::GameGuiWnd {
    public:
        THPauseMenu() noexcept
        {
            SetTitle("Pause Menu");
            SetFade(0.8f, 0.1f);
            SetSize(384.f, 448.f);
            SetPos(32.f, 16.f);
            SetItemWidth(-60);
            SetStyle(ImGuiStyleVar_WindowRounding, 0.0f);
            SetStyle(ImGuiStyleVar_WindowBorderSize, 0.0f);
        }

    public:

        bool el_bgm_signal { false };
        bool el_bgm_changed { false };

        enum state {
            STATE_CLOSE = 0,
            STATE_RESUME = 1,
            STATE_EXIT = 2,
            STATE_RESTART = 3,
            STATE_OPEN = 4,
            STATE_TAKEOVER = 5,
            STATE_BACK = 6,
            STATE_NEXT_MISS = 7,
        };
        enum signal {
            SIGNAL_NONE = 0,
            SIGNAL_RESUME = 1,
            SIGNAL_EXIT = 2,
            SIGNAL_RESTART = 3,
            SIGNAL_TAKEOVER = 4,
            SIGNAL_BACK = 5,
            SIGNAL_NEXT_MISS = 6,
        };
        // Replays show takeover and 5 seconds back, or a retry from the takeover point once taken over.
        void SetMode(bool replay, bool takenOver)
        {
            replayMode = replay;
            takenOverMode = takenOver;
            if (replay)
                inSettings = false;
        }
        signal PMState()
        {
            switch (mState) {
            case THPauseMenu::STATE_TAKEOVER:
                return StateTakeover();
            case THPauseMenu::STATE_BACK:
                return StateBack();
            case THPauseMenu::STATE_NEXT_MISS:
                return StateNextMiss();
            case THPauseMenu::STATE_CLOSE:
                return StateClose();
            case THPauseMenu::STATE_RESUME:
                return StateResume();
            case THPauseMenu::STATE_EXIT:
                return StateExit();
            case THPauseMenu::STATE_RESTART:
                return StateRestart();
            case THPauseMenu::STATE_OPEN:
                return StateOpen();
            default:
                return SIGNAL_NONE;
            }
        }

    protected:
        void ResetFocus()
        {
            *mNavFocus = 0;
            *mTakeoverNav = 0;
            *mRetryTakeoverNav = 0;
        }
        signal StateTakeover()
        {
            if (mState != STATE_TAKEOVER) {
                mState = STATE_TAKEOVER;
                mFrameCounter = 0;
            }

            if (mFrameCounter == 1) {
                ResetFocus();
                Close();
            } else if (mFrameCounter == 10) {
                StateClose();
                return SIGNAL_TAKEOVER;
            }

            return SIGNAL_NONE;
        }
        signal StateBack()
        {
            if (mState != STATE_BACK) {
                mState = STATE_BACK;
                mFrameCounter = 0;
            }

            if (mFrameCounter == 1) {
                ResetFocus();
                Close();
            } else if (mFrameCounter == 10) {
                StateClose();
                return SIGNAL_BACK;
            }

            return SIGNAL_NONE;
        }
        signal StateNextMiss()
        {
            if (mState != STATE_NEXT_MISS) {
                mState = STATE_NEXT_MISS;
                mFrameCounter = 0;
            }

            if (mFrameCounter == 1) {
                ResetFocus();
                Close();
            } else if (mFrameCounter == 10) {
                StateClose();
                return SIGNAL_NEXT_MISS;
            }

            return SIGNAL_NONE;
        }
        signal StateRestart()
        {
            if (mState != STATE_RESTART) {
                mState = STATE_RESTART;
                mFrameCounter = 0;
            }

            if (mFrameCounter == 1) {
                ResetFocus();
                inSettings = false;

                if (!replayMode)
                    PracticeUi().State(5);

                Close();
            } else if (mFrameCounter == 10) {
                StateClose();
                return SIGNAL_RESTART;
            }

            return SIGNAL_NONE;
        }
        signal StateExit()
        {
            if (mState != STATE_EXIT) {
                mState = STATE_EXIT;
                mFrameCounter = 0;
            }

            if (mFrameCounter == 1) {
                ResetFocus();
                inSettings = false;
                Close();
            } else if (mFrameCounter == 10) {
                StateClose();
                return SIGNAL_EXIT;
            }

            return SIGNAL_NONE;
        }
        signal StateResume()
        {
            if (mState != STATE_RESUME) {
                mState = STATE_RESUME;
                mFrameCounter = 0;
            }

            if (mFrameCounter == 1) {
                ResetFocus();
                inSettings = false;
                Close();
            } else if (mFrameCounter == 10) {
                StateClose();
                return SIGNAL_RESUME;
            }

            return SIGNAL_NONE;
        }
        signal StateClose()
        {
            if (mState != STATE_CLOSE) {
                mState = STATE_CLOSE;
                mFrameCounter = 0;
            }

            if (mFrameCounter > 5) {
                return StateOpen();
            }

            return SIGNAL_NONE;
        }
        signal StateOpen()
        {
            if (mState != STATE_OPEN) {
                mState = STATE_OPEN;
                mFrameCounter = 0;
            }

            if (mFrameCounter == 1) {
                Open();
            }
            if (mFrameCounter > 10) {
                if (Gui::KeyboardInputGetSingle(VK_ESCAPE))
                    StateResume();
                else if (Gui::KeyboardInputGetRaw(0x51))
                    StateExit();
                else if (Gui::KeyboardInputGetRaw(0x52) && (!replayMode || takenOverMode))
                    StateRestart();
            }

            return SIGNAL_NONE;
        }

        virtual void OnPreUpdate() override
        {
            if (mFrameCounter < UINT_MAX)
                mFrameCounter++;
        }
        virtual void OnLocaleChange() override
        {
            switch (Gui::LocaleGet()) {
            case LOCALE_ZH_CN:
                SetItemWidth(-60.0f);
                break;
            case LOCALE_EN_US:
                SetItemWidth(-60.0f);
                break;
            case LOCALE_JA_JP:
                SetItemWidth(-65.0f);
                break;
            default:
                break;
            }
        }
        virtual void OnContentUpdate() override
        {
            if (replayMode) {
                ImGui::Dummy(ImVec2(10.0f, 140.0f));
                ImGui::Indent(99.0f);
                if (!takenOverMode) {
                    if (mTakeover())
                        StateTakeover();
                    ImGui::Spacing();
                    if (mBack())
                        StateBack();
                    ImGui::Spacing();
                    if (mNextMiss())
                        StateNextMiss();
                } else if (mRetryTakeover())
                    StateRestart();
                ImGui::Spacing();
                if (mReplayExit())
                    StateExit();
                ImGui::Spacing();
                if (mReplayResume())
                    StateResume();
                if (!takenOverMode) {
                    ImGui::Spacing();
                    *mReplayRewind = ReplayRewind();
                    if (mReplayRewind())
                        SetReplayRewind(*mReplayRewind);
                }
                ImGui::Unindent();
                if (takenOverMode)
                    mRetryTakeoverNav();
                else
                    mTakeoverNav();
                return;
            }
            ImGui::Dummy(ImVec2(10.0f, inSettings ? 10.0f : 140.0f));
            ImGui::Indent(119.0f);
            if (mRestart())
                StateRestart();
            ImGui::Spacing();
            if (mExit())
                StateExit();
            ImGui::Spacing();
            if (mResume())
                StateResume();
            ImGui::Spacing();
            if (mSettings())
                inSettings = !inSettings;
            ImGui::Spacing();
            *mAutoRetry = AutoRetry();
            if (mAutoRetry())
                SetAutoRetry(*mAutoRetry);
            *mRetryOnClear = RetryOnClear();
            if (mRetryOnClear())
                SetRetryOnClear(*mRetryOnClear);
            *mAutoSave = AutoSaveReplay();
            if (mAutoSave())
                SetAutoSaveReplay(*mAutoSave);
            ImGui::Spacing();
            if (!inSettings) {
                ImGui::Unindent();
                mNavFocus();
            } else {
                ImGui::Unindent(67.0f);
                PracticeUi().PracticeMenu(mNavFocus);
            }
        }

        // Var
        state mState = STATE_CLOSE;
        unsigned int mFrameCounter = 0;
        bool inSettings = false;
        bool replayMode = false;
        bool takenOverMode = false;

        Gui::GuiButton mTakeover { TH06NC_TAKEOVER, 170.0f, 25.0f };
        Gui::GuiButton mRetryTakeover { TH06NC_REWIND, 170.0f, 25.0f };
        Gui::GuiButton mBack { TH06NC_REPLAY_BACK, 170.0f, 25.0f };
        Gui::GuiButton mNextMiss { TH06NC_NEXT_MISS, 170.0f, 25.0f };
        Gui::GuiButton mReplayExit { TH_EXIT, 170.0f, 25.0f };
        Gui::GuiButton mReplayResume { TH_RESUME, 170.0f, 25.0f };
        Gui::GuiNavFocus mTakeoverNav { TH06NC_TAKEOVER, TH06NC_REPLAY_BACK, TH06NC_NEXT_MISS, TH_EXIT, TH_RESUME, TH06NC_REPLAY_REWIND };
        Gui::GuiNavFocus mRetryTakeoverNav { TH06NC_REWIND, TH_EXIT, TH_RESUME };

        Gui::GuiButton mResume { TH_RESUME, 130.0f, 25.0f };
        Gui::GuiButton mExit { TH_EXIT, 130.0f, 25.0f };
        Gui::GuiButton mRestart { TH_RESTART, 130.0f, 25.0f };
        Gui::GuiButton mSettings { TH_TWEAK, 130.0f, 25.0f };
        Gui::GuiCheckBox mAutoRetry { TH06NC_AUTO_RETRY };
        Gui::GuiCheckBox mRetryOnClear { TH06NC_RETRY_ON_CLEAR };
        Gui::GuiCheckBox mAutoSave { TH06NC_AUTO_SAVE_REPLAY };
        Gui::GuiCheckBox mReplayRewind { TH06NC_REPLAY_REWIND };

        Gui::GuiNavFocus mNavFocus { TH_RESTART, TH_EXIT, TH_RESUME, TH_TWEAK, TH06NC_AUTO_RETRY, TH06NC_RETRY_ON_CLEAR, TH06NC_AUTO_SAVE_REPLAY,
            TH_STAGE, TH_MODE, TH_WARP,
            TH_MID_STAGE, TH_END_STAGE, TH_NONSPELL, TH_SPELL, TH_PHASE,
            TH_LIFE, TH_BOMB, TH_SCORE, TH_POWER, TH_GRAZE, TH_POINT,
            TH06_RANK, TH06NC_CUSTOM_RANK, TH06_FS };
    };
