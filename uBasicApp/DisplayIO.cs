//  Copyright (c) 2017, Jeremy Green All rights reserved.
using System;
using uBasicLibrary;

namespace uBasicApp
{
    public class DisplayIO : IDefaultIO
    {
        #region Event handling

        /// <summary>
        /// Occurs when the uBasic receives a message.
        /// </summary>
        public event EventHandler<TextEventArgs> TextReceived;
        public event EventHandler InputRequested;

        /// <summary>
        /// Handles the actual event
        /// </summary>
        /// <param name="e"></param>
        protected virtual void OnTextReceived(TextEventArgs e)
        {
            EventHandler<TextEventArgs> handler = TextReceived;
            if (handler != null)
                handler(this, e);
        }

        /// <summary>
        /// Notifies that there is input required
        /// </summary>
        /// <param name="e"></param>
        protected virtual void OnInputRequested(EventArgs e)
        {
            EventHandler handler = InputRequested;
            if (handler != null)
                handler(this, e);
        }

        #endregion
        #region Fields

        // Formatting constraints

        private int _consoleHeight = 80;
        private int _consoleWidth = 75;
        private int _consoleLeft = 0;
        private int _consoleTop = 0;
        private int _zoneWidth = 15;
        private int _compactWidth = 3;
        private Cursor _cursor;
        private string _input = "";
        private string _output = "";
        protected readonly object _lockObject = new Object();

        struct Cursor
        {
            int _left;
            int _top;

            public Cursor(int left, int top)
            {
                _left = left;
                _top = top;
            }

            public int Left
            {
                get
                {
                    return (_left);
                }
                set
                {
                    _left = value;
                }
            }
            public int Top
            {
                get
                {
                    return (_top);
                }
                set
                {
                    _top = value;
                }
            }
        }

        #endregion
        #region Constructors
		#endregion		
        #region Properties

        public int Width
        {
            get
            {
                return (_consoleWidth);
            }
			set
            {
                _consoleWidth = value;
            }
        }

        public int Height
        {
            get
            {
                return (_consoleHeight);
            }
			set
            {
                _consoleHeight = value;
            }
        }

        public int Left
        {
            get
            {
                return (_consoleLeft);
            }
            set
            {
                _consoleLeft = value;
            }
        }

        public int Top
        {
            get
            {
                return (_consoleTop);
            }
            set
            {
                _consoleTop = value;
            }
        }

        public string Input
        {
            set
            {
                // need to wait here while the input is being read
                lock (_lockObject)
                {
                    _input = _input + value;
                }
            }
        }

        public string Output
        {
            get
            {
                string temp;
                // need to wait here while the output is being written
                lock (_lockObject)
                {
                    temp = _output;
                    _output = "";
                }
                return (temp);
            }
        }

        public int CursorLeft
        {
            get
            {
                return (_cursor.Left);
            }
            set
            {
                _cursor.Left = value;
            }
        }

        public int CursorTop
        {
            get
            {
                return (_cursor.Top);
            }
            set
            {
                _cursor.Top = value;
            }
        }

        public int Zone
        {
            get
            {
                return (_zoneWidth);
            }
            set
            {
                _zoneWidth = value;
            }
        }

        public int Compact
        {
            get
            {
                return (_compactWidth);
            }
            set
            {
                _compactWidth = value;
            }
        }

        #endregion
        #region Methods

        public void Put(char c)
        {
            lock (_lockObject)
            {
                _output = _output + c;
            }
            TextEventArgs args = new TextEventArgs(c.ToString());
            OnTextReceived(args);
        }

        public void Out(string s)
        {
            lock (_lockObject)
            {
                s = s.Replace("\n", "\r\n");
                _output = _output + s;
            }
            TextEventArgs args = new TextEventArgs(s);
            OnTextReceived(args);
        }

        public char Get()
        {
            lock (_lockObject)
            {
                if (_input.Length == 0)
                {
                    return '\0';
                }

                char value = _input[0];
                _input = _input.Substring(1);
                return value;
            }
        }

        /// <summary>
        /// Reads the next line of input.
        /// </summary>
        /// <returns>The next line from the input buffer.</returns>
        public string In()
        {
            string value = "";
            OnInputRequested(EventArgs.Empty);
            do
            {
                lock (_lockObject)
                {
                    int pos = _input.IndexOfAny(new[] { '\r', '\n' });
                    if (pos > -1)
                    {
                        value = _input.Substring(0, pos);
                        int removeLength = pos + 1;
                        if (_input[pos] == '\r' && removeLength < _input.Length && _input[removeLength] == '\n')
                        {
                            removeLength++;
                        }

                        _input = _input.Substring(removeLength);
                    }
                }

                if (value.Length == 0)
                {
                    System.Threading.Thread.Sleep(25);
                }
            }
            while (value.Length == 0);
            return (value);
        }

        public void Error(string e)
        {
            System.Console.Error.Write(e);
        }

        public void Reset()
        {
            _input = "";
            _output = "";
        }

        #endregion
    }
}
